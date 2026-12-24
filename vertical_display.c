#include "vertical_display.h"
#include <string.h>
#include <math.h>

#define SCROLL_INTERVAL_MS 200
#define VISIBLE_LINES 8
#define PAUSE_ANIMATION_FRAMES 4

static gboolean scroll_animation(gpointer user_data);

static const gchar* PAUSE_FRAMES[] = {
    "P\nA\nU\nS\nE\nD\n⣿",
    "P\nA\nU\nS\nE\nD\n⣷",
    "P\nA\nU\nS\nE\nD\n⣧",
    "P\nA\nU\nS\nE\nD\n⣏"
};

// Sanitize text safely (ASCII-safe, no UB on UTF-8 signed chars, O(n))
static gchar* sanitize_text(const gchar *text) {
    if (!text || text[0] == '\0') return g_strdup("UNKNOWN");

    gsize len = strlen(text);
    GString *result = g_string_sized_new(len);

    for (gsize i = 0; i < len; i++) {
        gchar c = text[i];
        if (g_ascii_isalnum(c) || c == ' ' || c == '-' || c == '\'' || c == '&') {
            g_string_append_c(result, c);
        }
    }

    gchar *sanitized = g_string_free(result, FALSE);
    if (strlen(sanitized) < 2) {
        g_free(sanitized);
        return g_strdup("UNKNOWN");
    }

    return sanitized;
}

// Format text vertically
static gchar* format_vertical_text(const gchar *text) {
    if (!text || text[0] == '\0') return g_strdup("");

    gchar *clean_text = sanitize_text(text);
    gsize len = strlen(clean_text);
    GString *result = g_string_sized_new(len * 2);

    for (gsize i = 0; i < len; i++) {
        gchar c = clean_text[i];

        if (c >= 'a' && c <= 'z') {
            c = (gchar)(c - 32);
        }

        if (c == ' ') {
            g_string_append(result, "\n\n");
        } else {
            g_string_append_c(result, c);
            g_string_append_c(result, '\n');
        }
    }

    g_free(clean_text);
    return g_string_free(result, FALSE);
}

// Pre-compute vertical scroll lines once per track change
static void rebuild_cached_lines(VerticalDisplayState *state) {
    g_clear_pointer(&state->cached_lines, g_strfreev);
    state->cached_line_count = 0;

    gchar *song_text = format_vertical_text(state->current_title);
    gchar *artist_text = format_vertical_text(state->current_artist);

    GString *full = g_string_new("");
    g_string_append_printf(full, "%s\nB\nY\n\n%s", song_text, artist_text);

    state->cached_lines = g_strsplit(full->str, "\n", -1);
    state->cached_line_count = (gint)g_strv_length(state->cached_lines);

    g_string_free(full, TRUE);
    g_free(song_text);
    g_free(artist_text);
}

// Format time vertically
static gchar* format_vertical_time(gint64 position_us, gint64 length_us) {
    (void)length_us;
    if (position_us < 0) position_us = 0;

    gint64 pos_seconds = position_us / 1000000;
    gint minutes = (gint)((pos_seconds / 60) % 100);
    gint seconds = (gint)(pos_seconds % 60);

    return g_strdup_printf("%d\n%d\n:\n%d\n%d",
                           minutes / 10, minutes % 10,
                           seconds / 10, seconds % 10);
}

// Status animation (PAUSED loop)
static gboolean animate_paused(gpointer user_data) {
    VerticalDisplayState *state = (VerticalDisplayState *)user_data;

    if (state->current_mode != DISPLAY_MODE_STATUS_PAUSED) {
        state->status_animation_timer = 0;
        return G_SOURCE_REMOVE;
    }

    if (state->is_showing) {
        const gchar *frame = PAUSE_FRAMES[state->animation_frame % PAUSE_ANIMATION_FRAMES];
        gtk_label_set_text(GTK_LABEL(state->label), frame);
    }

    state->animation_frame++;
    return G_SOURCE_CONTINUE;
}

// Show PLAYING briefly then return to timer
static gboolean show_playing_status(gpointer user_data) {
    VerticalDisplayState *state = (VerticalDisplayState *)user_data;

    if (state->animation_frame >= 4) {
        state->current_mode = DISPLAY_MODE_TIME;
        state->status_animation_timer = 0;

        gchar *time_text = format_vertical_time(state->current_position, state->track_length);
        gtk_label_set_text(GTK_LABEL(state->label), time_text);
        g_free(time_text);

        return G_SOURCE_REMOVE;
    }

    if (state->animation_frame % 2 == 0) {
        gtk_label_set_text(GTK_LABEL(state->label), "P\nL\nA\nY\n▶");
    } else {
        gtk_label_set_text(GTK_LABEL(state->label), "P\nL\nA\nY\n◆");
    }
    state->animation_frame++;
    return G_SOURCE_CONTINUE;
}

// Show SKIPPING briefly then scroll track
static gboolean show_skip_status(gpointer user_data) {
    VerticalDisplayState *state = (VerticalDisplayState *)user_data;

    if (state->animation_frame >= 4) {
        state->status_animation_timer = 0;

        state->current_mode = DISPLAY_MODE_SCROLL_TRACK;
        state->scroll_index = 0;
        if (state->scroll_timer > 0) {
            g_source_remove(state->scroll_timer);
        }
        state->scroll_timer = g_timeout_add(SCROLL_INTERVAL_MS, scroll_animation, state);

        return G_SOURCE_REMOVE;
    }

    static const gchar *arrows[] = {"►", "►►", "►►►", "►►"};
    gchar *text = g_strdup_printf("S\nK\nI\nP\n%s", arrows[state->animation_frame % 4]);
    gtk_label_set_text(GTK_LABEL(state->label), text);
    g_free(text);

    state->animation_frame++;
    return G_SOURCE_CONTINUE;
}

// Scroll animation callback - TOP TO BOTTOM using pre-computed lines
static gboolean scroll_animation(gpointer user_data) {
    VerticalDisplayState *state = (VerticalDisplayState *)user_data;

    if (state->current_mode != DISPLAY_MODE_SCROLL_TRACK) {
        state->scroll_timer = 0;
        return G_SOURCE_REMOVE;
    }

    if (!state->cached_lines) {
        rebuild_cached_lines(state);
    }

    gint total_lines = state->cached_line_count;
    gint max_scroll = total_lines - VISIBLE_LINES;
    if (max_scroll < 0) max_scroll = 0;

    if (state->scroll_index > max_scroll) {
        state->current_mode = DISPLAY_MODE_TIME;
        state->scroll_timer = 0;

        gchar *time_text = format_vertical_time(state->current_position, state->track_length);
        gtk_label_set_text(GTK_LABEL(state->label), time_text);
        g_free(time_text);

        return G_SOURCE_REMOVE;
    }

    GString *visible = g_string_sized_new(VISIBLE_LINES * 4);

    gint start_line = state->scroll_index;
    gint end_line = start_line + VISIBLE_LINES;
    if (end_line > total_lines) end_line = total_lines;

    for (gint i = start_line; i < end_line; i++) {
        if (i > start_line) {
            g_string_append_c(visible, '\n');
        }
        g_string_append(visible, state->cached_lines[i]);
    }

    gint lines_shown = end_line - start_line;
    for (gint i = lines_shown; i < VISIBLE_LINES; i++) {
        g_string_append_c(visible, '\n');
    }

    gtk_label_set_text(GTK_LABEL(state->label), visible->str);
    g_string_free(visible, TRUE);

    state->scroll_index++;
    return G_SOURCE_CONTINUE;
}

// Update timer display (only when visible, playing, and in TIME mode)
static gboolean update_timer_display(gpointer user_data) {
    VerticalDisplayState *state = (VerticalDisplayState *)user_data;

    if (state->is_paused || state->current_mode != DISPLAY_MODE_TIME) {
        return G_SOURCE_CONTINUE;
    }

    if (state->is_showing) {
        gchar *time_text = format_vertical_time(state->current_position, state->track_length);
        gtk_label_set_text(GTK_LABEL(state->label), time_text);
        g_free(time_text);
    }

    state->current_position += 1000000;
    return G_SOURCE_CONTINUE;
}

VerticalDisplayState* vertical_display_init(gdouble ui_scale, gboolean show_text) {
    VerticalDisplayState *state = g_new0(VerticalDisplayState, 1);
    gdouble s = (ui_scale >= 1.0) ? ui_scale : 1.0;
    state->show_text = show_text;

    state->container = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(state->container, "vertical-display-container");
    gtk_widget_set_halign(state->container, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(state->container, GTK_ALIGN_CENTER);
    gtk_widget_set_hexpand(state->container, TRUE);
    gtk_widget_set_vexpand(state->container, TRUE);
    gtk_widget_set_overflow(state->container, GTK_OVERFLOW_HIDDEN);
    gtk_widget_set_size_request(state->container, (gint)round(32.0 * s), (gint)round(280.0 * s));

    state->label = gtk_label_new("");
    gtk_widget_add_css_class(state->label, "vertical-display-label");
    gtk_label_set_justify(GTK_LABEL(state->label), GTK_JUSTIFY_CENTER);
    gtk_widget_set_valign(state->label, GTK_ALIGN_CENTER);
    gtk_widget_set_halign(state->label, GTK_ALIGN_CENTER);
    gtk_widget_set_vexpand(state->label, TRUE);

    gtk_box_append(GTK_BOX(state->container), state->label);

    state->is_showing = FALSE;
    state->scroll_index = 0;
    state->fade_opacity = 0.0;
    state->current_mode = DISPLAY_MODE_TIME;
    state->is_paused = TRUE;
    state->animation_frame = 0;

    state->current_title = g_strdup("NO TRACK");
    state->current_artist = g_strdup("NO ARTIST");
    rebuild_cached_lines(state);

    state->update_timer = g_timeout_add_seconds(1, update_timer_display, state);

    return state;
}

void vertical_display_show(VerticalDisplayState *state) {
    if (!state) return;

    state->is_showing = TRUE;
    gtk_widget_set_visible(state->container, TRUE);
    gtk_widget_set_opacity(state->container, 1.0);

    if (state->current_mode == DISPLAY_MODE_TIME) {
        gchar *time_text = format_vertical_time(state->current_position, state->track_length);
        gtk_label_set_text(GTK_LABEL(state->label), time_text);
        g_free(time_text);
    }
}

void vertical_display_hide(VerticalDisplayState *state) {
    if (!state) return;

    state->is_showing = FALSE;
    gtk_widget_set_opacity(state->container, 0.0);
}

void vertical_display_start_scroll(VerticalDisplayState *state) {
    if (!state) return;

    if (state->is_paused) {
        // If paused, show the PAUSED animation frame immediately
        if (state->scroll_timer > 0) {
            g_source_remove(state->scroll_timer);
            state->scroll_timer = 0;
        }
        state->current_mode = DISPLAY_MODE_STATUS_PAUSED;
        gtk_label_set_text(GTK_LABEL(state->label),
                           PAUSE_FRAMES[state->animation_frame % PAUSE_ANIMATION_FRAMES]);
        if (state->status_animation_timer == 0) {
            state->status_animation_timer = g_timeout_add(500, animate_paused, state);
        }
        return;
    }

    if (!state->show_text) {
        // Text scrolling disabled — show clean dot-matrix timer instead
        state->current_mode = DISPLAY_MODE_TIME;
        gchar *time_text = format_vertical_time(state->current_position, state->track_length);
        gtk_label_set_text(GTK_LABEL(state->label), time_text);
        g_free(time_text);
        return;
    }

    if (state->current_mode == DISPLAY_MODE_STATUS_SKIPPING) {
        return;
    }

    if (state->scroll_timer > 0) {
        g_source_remove(state->scroll_timer);
        state->scroll_timer = 0;
    }
    if (state->status_animation_timer > 0) {
        g_source_remove(state->status_animation_timer);
        state->status_animation_timer = 0;
    }

    state->current_mode = DISPLAY_MODE_SCROLL_TRACK;
    state->scroll_index = 0;
    // Render frame 0 immediately so it's visible as soon as the morph fades in
    scroll_animation(state);
    if (state->current_mode == DISPLAY_MODE_SCROLL_TRACK) {
        state->scroll_timer = g_timeout_add(SCROLL_INTERVAL_MS, scroll_animation, state);
    }
}

void vertical_display_update_track(VerticalDisplayState *state,
                                   const gchar *title,
                                   const gchar *artist) {
    if (!state) return;

    if (!title || title[0] == '\0') title = "UNKNOWN TRACK";
    if (!artist || artist[0] == '\0') artist = "UNKNOWN ARTIST";

    if (g_strcmp0(state->current_title, title) == 0 &&
        g_strcmp0(state->current_artist, artist) == 0) {
        return;
    }

    g_free(state->current_title);
    g_free(state->current_artist);
    state->current_title = g_strdup(title);
    state->current_artist = g_strdup(artist);
    rebuild_cached_lines(state);

    // If currently showing SKIP animation, let it finish naturally
    if (!state->show_text) {
        // Text scrolling disabled — show clean dot-matrix timer instead
        state->current_mode = DISPLAY_MODE_TIME;
        gchar *time_text = format_vertical_time(state->current_position, state->track_length);
        gtk_label_set_text(GTK_LABEL(state->label), time_text);
        g_free(time_text);
        return;
    }

    if (state->current_mode == DISPLAY_MODE_STATUS_SKIPPING) {
        return;
    }

    if (state->scroll_timer > 0) {
        g_source_remove(state->scroll_timer);
        state->scroll_timer = 0;
    }
    if (state->status_animation_timer > 0) {
        g_source_remove(state->status_animation_timer);
        state->status_animation_timer = 0;
    }

    // Only start scrolling immediately if currently visible; otherwise
    // vertical_display_start_scroll() will kick it off when entering idle mode.
    if (state->is_showing && state->show_text) {
        state->current_mode = DISPLAY_MODE_SCROLL_TRACK;
        state->scroll_index = 0;
        scroll_animation(state);
        if (state->current_mode == DISPLAY_MODE_SCROLL_TRACK) {
            state->scroll_timer = g_timeout_add(SCROLL_INTERVAL_MS, scroll_animation, state);
        }
    }
}

void vertical_display_update_position(VerticalDisplayState *state,
                                      gint64 position,
                                      gint64 length) {
    if (!state) return;

    state->current_position = position;
    state->track_length = length;
}

void vertical_display_set_paused(VerticalDisplayState *state, gboolean paused) {
    if (!state) return;

    state->is_paused = paused;

    if (state->status_animation_timer > 0) {
        g_source_remove(state->status_animation_timer);
        state->status_animation_timer = 0;
    }

    if (paused) {
        if (state->scroll_timer > 0) {
            g_source_remove(state->scroll_timer);
            state->scroll_timer = 0;
        }
        state->current_mode = DISPLAY_MODE_STATUS_PAUSED;
        state->animation_frame = 0;
        if (state->is_showing) {
            gtk_label_set_text(GTK_LABEL(state->label), PAUSE_FRAMES[0]);
        }
        state->status_animation_timer = g_timeout_add(500, animate_paused, state);
    } else {
        // Don't clobber an active track scroll if already scrolling
        if (state->current_mode == DISPLAY_MODE_SCROLL_TRACK && state->scroll_timer > 0) {
            return;
        }
        state->current_mode = DISPLAY_MODE_STATUS_PLAYING;
        state->animation_frame = 0;
        state->status_animation_timer = g_timeout_add(250, show_playing_status, state);
    }
}

void vertical_display_notify_skip(VerticalDisplayState *state) {
    if (!state) return;

    if (state->status_animation_timer > 0) {
        g_source_remove(state->status_animation_timer);
        state->status_animation_timer = 0;
    }
    if (state->scroll_timer > 0) {
        g_source_remove(state->scroll_timer);
        state->scroll_timer = 0;
    }

    state->current_mode = DISPLAY_MODE_STATUS_SKIPPING;
    state->animation_frame = 0;
    state->status_animation_timer = g_timeout_add(200, show_skip_status, state);
}

void vertical_display_cleanup(VerticalDisplayState *state) {
    if (!state) return;

    if (state->scroll_timer > 0) {
        g_source_remove(state->scroll_timer);
        state->scroll_timer = 0;
    }
    if (state->status_animation_timer > 0) {
        g_source_remove(state->status_animation_timer);
        state->status_animation_timer = 0;
    }
    if (state->update_timer > 0) {
        g_source_remove(state->update_timer);
        state->update_timer = 0;
    }

    g_clear_pointer(&state->cached_lines, g_strfreev);
    g_free(state->current_title);
    g_free(state->current_artist);
    g_free(state);
}
