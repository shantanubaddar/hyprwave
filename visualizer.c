#include "visualizer.h"
#include <math.h>
#include <string.h>

#define SMOOTHING_FACTOR 0.7
#define MIN_BAR_HEIGHT 2
#define MAX_BAR_HEIGHT 24

// Process audio samples into bar heights (runs on PulseAudio thread).
// Single-writer to atomic bar_heights[]; GTK thread only reads.
static void process_audio_samples(VisualizerState *state, const float *samples, size_t n_samples) {
    if (n_samples == 0) return;

    size_t samples_per_bin = n_samples / VISUALIZER_BARS;

    gdouble gain = 10.0 * state->sensitivity;

    if (samples_per_bin == 0) {
        for (int i = 0; i < VISUALIZER_BARS; i++) {
            if ((size_t)i < n_samples) {
                gdouble val = (gdouble)(samples[i] * samples[i]);
                gdouble normalized = sqrt(val) * gain;
                if (normalized > 1.0) normalized = 1.0;
                state->bar_smoothed[i] = (SMOOTHING_FACTOR * state->bar_smoothed[i]) +
                                         ((1.0 - SMOOTHING_FACTOR) * normalized);
            } else {
                state->bar_smoothed[i] *= SMOOTHING_FACTOR;
            }
            double out = state->bar_smoothed[i] < 0.01 ? 0.0 : state->bar_smoothed[i];
            atomic_store_explicit(&state->bar_heights[i], out, memory_order_relaxed);
        }
        return;
    }

    for (int i = 0; i < VISUALIZER_BARS; i++) {
        gdouble sum = 0.0;
        size_t start = (size_t)i * samples_per_bin;
        size_t end   = start + samples_per_bin;

        for (size_t j = start; j < end && j < n_samples; j++) {
            sum += (gdouble)samples[j] * (gdouble)samples[j];
        }

        gdouble rms        = sqrt(sum / (gdouble)samples_per_bin);
        gdouble normalized = rms * gain;
        if (normalized > 1.0) normalized = 1.0;

        state->bar_smoothed[i] = (SMOOTHING_FACTOR * state->bar_smoothed[i]) +
                                 ((1.0 - SMOOTHING_FACTOR) * normalized);
        double out = state->bar_smoothed[i] < 0.01 ? 0.0 : state->bar_smoothed[i];
        atomic_store_explicit(&state->bar_heights[i], out, memory_order_relaxed);
    }
}

// PulseAudio stream read callback (runs on PA thread)
static void pa_stream_read_callback(pa_stream *stream, size_t nbytes, void *userdata) {
    (void)nbytes;
    VisualizerState *state = (VisualizerState *)userdata;
    const void *data = NULL;
    size_t length = 0;

    if (pa_stream_peek(stream, &data, &length) < 0) {
        return;
    }

    // Handle PulseAudio stream holes: data == NULL && length > 0 MUST still be dropped
    if (!data) {
        if (length > 0) {
            pa_stream_drop(stream);
        }
        return;
    }

    const float *samples = (const float *)data;
    size_t n_samples = length / sizeof(float);

    process_audio_samples(state, samples, n_samples);
    pa_stream_drop(stream);
}

// Render loop — updates only bars whose pixel height actually changed.
// Runs ONLY while visualizer is active/resumed.
static gboolean update_visualizer(gpointer user_data) {
    VisualizerState *state = (VisualizerState *)user_data;

    for (int i = 0; i < VISUALIZER_BARS; i++) {
        double h = atomic_load_explicit(&state->bar_heights[i], memory_order_relaxed);
        if (h < 0.01) h = 0.0;

        gint bar_height = state->min_bar_height +
                          (gint)(h * (state->max_bar_height - state->min_bar_height));

        if (bar_height == state->last_bar_heights[i]) {
            continue;
        }

        state->last_bar_heights[i] = bar_height;
        gtk_widget_set_size_request(state->bars[i], state->bar_width, bar_height);
        gtk_widget_set_opacity(state->bars[i], (bar_height <= state->min_bar_height) ? 0.0 : 1.0);
    }

    return G_SOURCE_CONTINUE;
}

// Fade-in animation used by visualizer_show() (the SIGUSR1 restore path)
static gboolean fade_visualizer(gpointer user_data) {
    VisualizerState *state = (VisualizerState *)user_data;

    if (state->is_showing) {
        state->fade_opacity += 0.05;
        if (state->fade_opacity >= 1.0) {
            state->fade_opacity = 1.0;
            gtk_widget_set_opacity(state->container, 1.0);
            state->fade_timer = 0;
            return G_SOURCE_REMOVE;
        }
        gtk_widget_set_opacity(state->container, state->fade_opacity);
        return G_SOURCE_CONTINUE;
    }

    state->fade_timer = 0;
    return G_SOURCE_REMOVE;
}

// PulseAudio context state callback (runs on PA thread)
static void pa_context_state_callback(pa_context *context, void *userdata) {
    VisualizerState *state = (VisualizerState *)userdata;

    switch (pa_context_get_state(context)) {
        case PA_CONTEXT_READY: {
            if (state->pa_stream) {
                pa_stream_disconnect(state->pa_stream);
                pa_stream_unref(state->pa_stream);
                state->pa_stream = NULL;
            }

            pa_sample_spec sample_spec = {
                .format   = PA_SAMPLE_FLOAT32LE,
                .rate     = 48000,
                .channels = 1
            };

            state->pa_stream = pa_stream_new(context, "HyprWave Visualizer", &sample_spec, NULL);
            if (!state->pa_stream) {
                g_printerr("Failed to create PulseAudio stream\n");
                return;
            }

            pa_stream_set_read_callback(state->pa_stream, pa_stream_read_callback, state);

            pa_buffer_attr buffer_attr = {
                .maxlength = (uint32_t) -1,
                .fragsize  = 4096
            };

            // Avoid PA_STREAM_ADJUST_LATENCY so we don't force Hi-Fi/PipeWire sinks to renegotiate
            pa_stream_flags_t flags = PA_STREAM_DONT_INHIBIT_AUTO_SUSPEND;
            if (state->is_corked) {
                flags |= PA_STREAM_START_CORKED;
            }

            if (pa_stream_connect_record(state->pa_stream, "@DEFAULT_MONITOR@", &buffer_attr,
                                         flags) < 0) {
                g_printerr("Failed to connect PulseAudio stream\n");
                pa_stream_unref(state->pa_stream);
                state->pa_stream = NULL;
            } else {
                g_print("✓ Visualizer capturing playback audio (monitor)\n");
            }
            break;
        }
        case PA_CONTEXT_FAILED:
        case PA_CONTEXT_TERMINATED:
            g_printerr("PulseAudio context failed/terminated\n");
            break;
        default:
            break;
    }
}

VisualizerState* visualizer_init(gdouble ui_scale, gdouble sensitivity) {
    VisualizerState *state = g_new0(VisualizerState, 1);
    state->ui_scale       = (ui_scale >= 1.0) ? ui_scale : 1.0;
    state->sensitivity    = (sensitivity >= 0.1 && sensitivity <= 20.0) ? sensitivity : 1.0;
    state->bar_width      = (gint)round(3.0 * state->ui_scale);
    state->min_bar_height = (gint)round(MIN_BAR_HEIGHT * state->ui_scale);
    state->max_bar_height = (gint)round(MAX_BAR_HEIGHT * state->ui_scale);
    if (state->bar_width < 2) state->bar_width = 2;
    if (state->min_bar_height < 2) state->min_bar_height = 2;
    state->is_showing   = FALSE;
    state->is_running   = FALSE;
    state->is_corked    = FALSE;
    state->fade_opacity = 0.0;

    for (int i = 0; i < VISUALIZER_BARS; i++) {
        atomic_init(&state->bar_heights[i], 0.0);
        state->bar_smoothed[i]     = 0.0;
        state->last_bar_heights[i] = state->min_bar_height;
    }

    GtkWidget *container = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    state->container = container;

    gtk_widget_set_overflow(container, GTK_OVERFLOW_HIDDEN);
    gtk_widget_set_halign(container, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(container, GTK_ALIGN_END);
    gtk_widget_set_hexpand(container, FALSE);
    gtk_widget_set_vexpand(container, FALSE);
    gtk_widget_set_size_request(container, (gint)round(275.0 * state->ui_scale), -1);
    gtk_widget_add_css_class(container, "visualizer-container");

    for (int i = 0; i < VISUALIZER_BARS; i++) {
        GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        state->bars[i] = bar;

        gtk_widget_add_css_class(bar, "visualizer-bar");
        gtk_widget_set_size_request(bar, -1, state->min_bar_height);
        gtk_widget_set_opacity(bar, 0.0);
        gtk_widget_set_visible(bar, TRUE);
        gtk_widget_set_valign(bar, GTK_ALIGN_END);
        gtk_widget_set_hexpand(bar, TRUE);
        gtk_widget_set_halign(bar, GTK_ALIGN_FILL);

        gtk_box_append(GTK_BOX(container), bar);
    }

    state->pa_mainloop = pa_threaded_mainloop_new();
    if (state->pa_mainloop) {
        state->pa_mainloop_api = pa_threaded_mainloop_get_api(state->pa_mainloop);
        state->pa_context      = pa_context_new(state->pa_mainloop_api, "HyprWave");
        if (state->pa_context) {
            pa_context_set_state_callback(state->pa_context, pa_context_state_callback, state);
        }
    }

    // Do NOT start render_timer yet — started on demand in visualizer_resume()
    state->render_timer = 0;

    return state;
}

void visualizer_pause(VisualizerState *state) {
    if (!state) return;

    if (state->render_timer > 0) {
        g_source_remove(state->render_timer);
        state->render_timer = 0;
    }

    if (state->is_running && state->pa_mainloop && !state->is_corked) {
        pa_threaded_mainloop_lock(state->pa_mainloop);
        state->is_corked = TRUE;
        if (state->pa_stream) {
            pa_operation *op = pa_stream_cork(state->pa_stream, 1, NULL, NULL);
            if (op) pa_operation_unref(op);
        }
        pa_threaded_mainloop_unlock(state->pa_mainloop);
    }
}

void visualizer_resume(VisualizerState *state) {
    if (!state) return;

    if (state->render_timer == 0) {
        state->render_timer = g_timeout_add(1000 / VISUALIZER_UPDATE_FPS, update_visualizer, state);
    }

    if (state->is_running && state->pa_mainloop && state->is_corked) {
        pa_threaded_mainloop_lock(state->pa_mainloop);
        state->is_corked = FALSE;
        if (state->pa_stream) {
            pa_operation *op = pa_stream_cork(state->pa_stream, 0, NULL, NULL);
            if (op) pa_operation_unref(op);
        }
        pa_threaded_mainloop_unlock(state->pa_mainloop);
    }
}

void visualizer_hide(VisualizerState *state) {
    if (!state) return;

    state->is_showing = FALSE;

    if (state->fade_timer > 0) {
        g_source_remove(state->fade_timer);
        state->fade_timer = 0;
    }

    visualizer_pause(state);
    gtk_widget_set_visible(state->container, FALSE);
}

void visualizer_show(VisualizerState *state) {
    if (!state) return;

    state->is_showing = TRUE;

    if (state->fade_timer > 0) {
        g_source_remove(state->fade_timer);
        state->fade_timer = 0;
    }

    gtk_widget_set_visible(state->container, TRUE);
    visualizer_resume(state);
    state->fade_opacity = 0.0;
    state->fade_timer   = g_timeout_add(16, fade_visualizer, state);
}

void visualizer_start(VisualizerState *state) {
    if (!state || !state->pa_context || !state->pa_mainloop) return;

    if (state->is_running) {
        visualizer_resume(state);
        return;
    }

    state->is_corked = FALSE;

    if (pa_context_connect(state->pa_context, NULL, PA_CONTEXT_NOFLAGS, NULL) < 0) {
        g_printerr("Failed to connect to PulseAudio\n");
        return;
    }

    if (pa_threaded_mainloop_start(state->pa_mainloop) < 0) {
        g_printerr("Failed to start PulseAudio mainloop\n");
        pa_context_disconnect(state->pa_context);
        return;
    }

    state->is_running = TRUE;
    visualizer_resume(state);
    g_print("✓ Visualizer audio capture started\n");
}

void visualizer_stop(VisualizerState *state) {
    if (!state) return;

    if (state->render_timer > 0) {
        g_source_remove(state->render_timer);
        state->render_timer = 0;
    }

    if (!state->is_running) return;

    // Stop the PA thread FIRST so no callbacks can race during teardown
    if (state->pa_mainloop) {
        pa_threaded_mainloop_stop(state->pa_mainloop);
    }

    if (state->pa_stream) {
        pa_stream_set_read_callback(state->pa_stream, NULL, NULL);
        pa_stream_disconnect(state->pa_stream);
        pa_stream_unref(state->pa_stream);
        state->pa_stream = NULL;
    }

    state->is_running = FALSE;
    state->is_corked  = FALSE;
    g_print("Visualizer audio capture stopped\n");
}

void visualizer_cleanup(VisualizerState *state) {
    if (!state) return;

    if (state->render_timer > 0) {
        g_source_remove(state->render_timer);
        state->render_timer = 0;
    }
    if (state->fade_timer > 0) {
        g_source_remove(state->fade_timer);
        state->fade_timer = 0;
    }

    visualizer_stop(state);

    if (state->pa_context) {
        pa_context_set_state_callback(state->pa_context, NULL, NULL);
        pa_context_disconnect(state->pa_context);
        pa_context_unref(state->pa_context);
        state->pa_context = NULL;
    }
    if (state->pa_mainloop) {
        pa_threaded_mainloop_free(state->pa_mainloop);
        state->pa_mainloop = NULL;
    }

    g_free(state);
}
