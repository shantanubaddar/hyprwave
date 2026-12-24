#include <gtk/gtk.h>
#include <gtk4-layer-shell.h>
#include <gio/gio.h>
#include <glib-unix.h>
#include <stdio.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <math.h>
#ifdef __GLIBC__
#include <malloc.h>
#endif
#include "layout.h"
#include "paths.h"
#include "notification.h"
#include "art.h"
#include "volume.h"
#include "visualizer.h"
#include "vertical_display.h"
#include "morph-animation-system.h"

typedef struct {
    GtkApplication *app;
    GtkWidget *window;
    GtkWidget *window_revealer;
    GtkWidget *revealer;
    GtkWidget *prev_icon;
    GtkWidget *play_icon;
    GtkWidget *next_icon;
    GtkWidget *expand_icon;
    GtkWidget *album_cover;
    GtkWidget *source_label;
    GtkWidget *track_title;
    GtkWidget *artist_label;
    GtkWidget *time_remaining;
    GtkWidget *progress_bar;
    GtkWidget *expanded_section;
    GtkWidget *expanded_with_volume;
    gint album_size;
    gint button_size;
    gint button_icon_size;

    gboolean is_playing;
    gboolean is_expanded;
    gboolean is_visible;
    gboolean is_seeking;

    GDBusConnection *dbus_conn;
    GDBusProxy *mpris_proxy;
    GCancellable *dbus_cancellable;
    GCancellable *art_cancellable;

    gchar *current_player;
    gchar *last_track_id;
    gchar *last_art_url;
    GdkPixbuf *cached_art_pixbuf;

    guint update_timer;
    guint notification_timer;
    guint idle_timer;
    guint reconnect_timer;
    guint re_enable_transitions_timer;
    guint clear_seeking_timer;
    guint delayed_reveal_timer;

    gchar *pending_title;
    gchar *pending_artist;
    gchar *pending_art_url;

    LayoutConfig *layout;
    NotificationState *notification;
    VolumeState *volume;

    GtkWidget *control_bar_container;
    GtkWidget *prev_btn;
    GtkWidget *play_btn;
    GtkWidget *next_btn;
    GtkWidget *expand_btn;

    // Ghost button overlay - purely visual fade effect during morph
    GtkWidget *ghost_overlay;
    GtkWidget *ghost_prev_btn;
    GtkWidget *ghost_play_btn;
    GtkWidget *ghost_next_btn;
    GtkWidget *ghost_expand_btn;

    VisualizerState *visualizer;
    VerticalDisplayState *vertical_display;
    MorphAnimation morph_anim;
    EasingCurve morph_easing;
    gboolean is_idle_mode;
    guint morph_tick_id;

    // Control bar natural size (with buttons visible) - used as exit animation target
    gint control_bar_width;
    gint control_bar_height;

    // D-Bus & Unix signal watchers
    guint dbus_watch_id;
    guint sigusr1_id;
    guint sigusr2_id;
    guint sighup_id;
    guint sigterm_id;
    guint sigint_id;
    guint rt_pipe_watch_id;
} AppState;

static GtkCssProvider *global_css_provider = NULL;
static GtkCssProvider *global_scale_provider = NULL;
static gboolean start_hidden = FALSE;
static int rt_signal_pipe[2] = { -1, -1 };

static void update_position(AppState *state);
static void update_metadata(AppState *state);
static void update_playback_status(AppState *state);
static void on_play_clicked(GtkButton *button, gpointer user_data);
static void on_next_clicked(GtkButton *button, gpointer user_data);
static void on_prev_clicked(GtkButton *button, gpointer user_data);
static void on_expand_clicked(GtkButton *button, gpointer user_data);
static void on_properties_changed(GDBusProxy *proxy, GVariant *changed_properties,
                                  GStrv invalidated_properties, gpointer user_data);
static void exit_idle_mode(AppState *state);
static void reset_idle_timer(AppState *state);
static gboolean enter_idle_mode(gpointer user_data);
static gboolean enter_vertical_idle_mode(gpointer user_data);
static void exit_vertical_idle_mode(AppState *state);
static void find_active_player(AppState *state);
static void on_shutdown(GtkApplication *app, gpointer user_data);

// ========================================
// CSS LOADING & LIVE HOT-RELOAD (SIGHUP)
// ========================================

static void reload_css(void) {
    if (!global_css_provider) {
        global_css_provider = gtk_css_provider_new();
        GdkDisplay *display = gdk_display_get_default();
        if (display) {
            gtk_style_context_add_provider_for_display(
                display,
                GTK_STYLE_PROVIDER(global_css_provider),
                GTK_STYLE_PROVIDER_PRIORITY_USER
            );
        }
    }

    gchar *css_path = get_style_path();
    GFile *base_file = g_file_new_for_path(css_path);
    GError *base_error = NULL;
    gchar *base_contents = NULL;
    gsize base_length = 0;

    if (g_file_load_contents(base_file, NULL, &base_contents, &base_length, NULL, &base_error)) {
        gtk_css_provider_load_from_string(global_css_provider, base_contents);
        g_free(base_contents);
    } else {
        g_warning("Failed to load CSS (%s): %s",
                  css_path, base_error ? base_error->message : "Unknown");
        g_clear_error(&base_error);
    }

    g_object_unref(base_file);
    free_path(css_path);
}

static void on_album_art_loaded(GdkPixbuf *pixbuf, gpointer user_data);

static void trim_heap_memory(void) {
#ifdef __GLIBC__
    malloc_trim(0);
#endif
}

static void apply_liquid_glass(AppState *state) {
    if (!state || !state->layout) return;
    gboolean enabled = state->layout->liquid_glass;

    if (state->window) {
        if (enabled) gtk_widget_add_css_class(state->window, "liquid-glass");
        else         gtk_widget_remove_css_class(state->window, "liquid-glass");
    }
    if (state->notification && state->notification->window) {
        if (enabled) gtk_widget_add_css_class(state->notification->window, "liquid-glass");
        else         gtk_widget_remove_css_class(state->notification->window, "liquid-glass");
    }
}

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
static void set_button_icon(GtkWidget *image,
                            const gchar *custom_path,
                            const gchar *fallback_svg,
                            gint pixel_size) {
    if (!image) return;

    if (custom_path && custom_path[0] != '\0') {
        if (g_file_test(custom_path, G_FILE_TEST_EXISTS)) {
            if (g_str_has_suffix(custom_path, ".svg") || g_str_has_suffix(custom_path, ".SVG")) {
                gtk_image_set_from_file(GTK_IMAGE(image), custom_path);
                gtk_image_set_pixel_size(GTK_IMAGE(image), pixel_size);
                return;
            }
            GError *err = NULL;
            gint decode_px = pixel_size * 2;
            GdkPixbuf *pb = gdk_pixbuf_new_from_file_at_scale(
                custom_path, decode_px, decode_px, TRUE, &err);
            if (pb && !err) {
                GdkTexture *tex = gdk_texture_new_for_pixbuf(pb);
                gtk_image_set_from_paintable(GTK_IMAGE(image), GDK_PAINTABLE(tex));
                gtk_image_set_pixel_size(GTK_IMAGE(image), pixel_size);
                g_object_unref(tex);
                g_object_unref(pb);
                return;
            }
            g_clear_error(&err);
            g_clear_object(&pb);
        } else {
            g_printerr("Warning: Custom icon not found: %s (using default %s)\n",
                       custom_path, fallback_svg);
        }
    }

    gchar *icon_path = get_icon_path(fallback_svg);
    gtk_image_set_from_file(GTK_IMAGE(image), icon_path);
    gtk_image_set_pixel_size(GTK_IMAGE(image), pixel_size);
    free_path(icon_path);
}
#pragma GCC diagnostic pop

static void apply_control_icons(AppState *state) {
    if (!state || !state->layout) return;
    state->button_icon_size = (gint)round((gdouble)state->layout->icon_size * state->layout->ui_scale);
    if (state->button_icon_size < 12) state->button_icon_size = 12;

    const gchar *play_custom = state->is_playing ? state->layout->icon_pause : state->layout->icon_play;
    const gchar *play_svg    = state->is_playing ? "pause.svg" : "play.svg";

    set_button_icon(state->prev_icon, state->layout->icon_previous, "previous.svg", state->button_icon_size);
    set_button_icon(state->play_icon, play_custom,                  play_svg,       state->button_icon_size);
    set_button_icon(state->next_icon, state->layout->icon_next,     "next.svg",     state->button_icon_size);

    if (state->ghost_overlay) {
        set_button_icon(gtk_button_get_child(GTK_BUTTON(state->ghost_prev_btn)),
                        state->layout->icon_previous, "previous.svg", state->button_icon_size);
        set_button_icon(gtk_button_get_child(GTK_BUTTON(state->ghost_play_btn)),
                        play_custom, play_svg, state->button_icon_size);
        set_button_icon(gtk_button_get_child(GTK_BUTTON(state->ghost_next_btn)),
                        state->layout->icon_next, "next.svg", state->button_icon_size);
    }
}

static void apply_scale_css(gdouble ui_s, gdouble card_s, gdouble glass_opacity) {
    if (!global_scale_provider) {
        global_scale_provider = gtk_css_provider_new();
        GdkDisplay *display = gdk_display_get_default();
        if (display) {
            gtk_style_context_add_provider_for_display(
                display,
                GTK_STYLE_PROVIDER(global_scale_provider),
                GTK_STYLE_PROVIDER_PRIORITY_USER + 1
            );
        }
    }

    gint glass_pct = (gint)round(glass_opacity * 100.0);
    if (glass_pct < 15) glass_pct = 15;
    if (glass_pct > 95) glass_pct = 95;

    if (fabs(ui_s - 1.0) < 0.05 && fabs(card_s - 1.0) < 0.05 && glass_pct == 55) {
        gtk_css_provider_load_from_string(global_scale_provider, "");
        return;
    }

    GString *css = g_string_sized_new(1536);

    // 0. Configurable Liquid Glass frost density
    if (glass_pct != 55) {
        g_string_append_printf(css,
            ".liquid-glass .control-container,\n"
            ".liquid-glass .control-container-horizontal,\n"
            ".liquid-glass .expanded-section,\n"
            ".liquid-glass .expanded-section-horizontal,\n"
            ".liquid-glass .volume-container,\n"
            ".liquid-glass .notification-container {\n"
            "    background-image:\n"
            "        linear-gradient(155deg,\n"
            "            rgba(255, 255, 255, 0.24) 0%%,\n"
            "            rgba(255, 255, 255, 0.06) 34%%,\n"
            "            rgba(255, 255, 255, 0.02) 66%%,\n"
            "            rgba(255, 255, 255, 0.11) 100%%),\n"
            "        linear-gradient(145deg,\n"
            "            color-mix(in srgb, var(--bg-primary) %d%%, transparent),\n"
            "            color-mix(in srgb, var(--bg-secondary) %d%%, transparent));\n"
            "}\n",
            glass_pct, glass_pct
        );
    }

    // 1. Global UI elements scaled by ui_scale (control bar, buttons, idle display, notifications)
    if (fabs(ui_s - 1.0) >= 0.05) {
        gint btn_sz       = (gint)round(44.0 * ui_s);
        gint pad_ctrl     = (gint)round(12.0 * ui_s);
        gint pad_ctrl_v   = (gint)round(8.0 * ui_s);
        gint pad_ctrl_h   = (gint)round(24.0 * ui_s);
        gint vdisp_fs     = (gint)round(28.0 * ui_s);
        gint notif_pad_v  = (gint)round(10.0 * ui_s);
        gint notif_pad_h  = (gint)round(12.0 * ui_s);
        gint notif_min_w  = (gint)round(280.0 * ui_s);
        gint notif_rad    = (gint)round(20.0 * ui_s);
        gint notif_alb_r  = (gint)round(16.0 * ui_s);
        gint notif_hdr_fs = (gint)round(10.0 * ui_s);
        gint notif_sng_fs = (gint)round(13.0 * ui_s);
        gint notif_art_fs = (gint)round(11.0 * ui_s);

        g_string_append_printf(css,
            ".control-container { padding: %dpx; }\n"
            ".control-container-horizontal { padding: %dpx %dpx; }\n"
            ".control-button { min-width: %dpx; min-height: %dpx; }\n"
            ".vertical-display-label { font-size: %dpx; }\n"
            ".notification-container { padding: %dpx %dpx; min-width: %dpx; border-radius: %dpx; }\n"
            ".notification-album { border-radius: %dpx; }\n"
            ".notification-header { font-size: %dpx; }\n"
            ".notification-song { font-size: %dpx; }\n"
            ".notification-artist { font-size: %dpx; }\n",
            pad_ctrl,
            pad_ctrl_v, pad_ctrl_h,
            btn_sz, btn_sz,
            vdisp_fs,
            notif_pad_v, notif_pad_h, notif_min_w, notif_rad,
            notif_alb_r,
            notif_hdr_fs, notif_sng_fs, notif_art_fs
        );
    }

    // 2. Expanded card + volume panel scaled by effective card_scale
    if (fabs(card_s - 1.0) >= 0.05) {
        gint pad_sec     = (gint)round(16.0 * card_s);
        gint rad_sec     = (gint)round(20.0 * card_s);
        gint rad_album   = (gint)round(16.0 * card_s);
        gint min_w_horiz = (gint)round(300.0 * card_s);
        gint fs_source   = (gint)round(11.0 * card_s);
        gint fs_title    = (gint)round(14.0 * card_s);
        gint fs_artist   = (gint)round(12.0 * card_s);
        gint fs_time     = (gint)round(12.0 * card_s);
        gint fs_vol_pct  = (gint)round(11.0 * card_s);
        gint vol_pad     = (gint)round(10.0 * card_s);
        gint vol_min_w   = (gint)round(34.0 * card_s);
        gint vol_icon_sz = (gint)round(18.0 * card_s);
        gint track_thick = (gint)round(5.0 * card_s);
        gint knob_sz     = (gint)round(12.0 * card_s);
        gint knob_margin = -(gint)round(4.0 * card_s);

        g_string_append_printf(css,
            ".expanded-section { padding: %dpx; border-radius: %dpx; }\n"
            ".expanded-section-horizontal { padding: %dpx; border-radius: %dpx; min-width: %dpx; }\n"
            ".album-cover { border-radius: %dpx; }\n"
            ".source-label { font-size: %dpx; }\n"
            ".track-title { font-size: %dpx; }\n"
            ".artist-label { font-size: %dpx; }\n"
            ".time-remaining { font-size: %dpx; }\n"
            ".volume-container { padding: %dpx; border-radius: %dpx; }\n"
            ".volume-icon { min-width: %dpx; min-height: %dpx; }\n"
            ".volume-percentage { font-size: %dpx; min-width: %dpx; }\n"
            "scale.track-progress > trough, scale.track-progress > trough > highlight { min-height: %dpx; }\n"
            "scale.track-progress > trough > slider { min-width: %dpx; min-height: %dpx; margin: %dpx; }\n"
            "scale.volume-slider > trough { min-width: %dpx; min-height: %dpx; }\n"
            "scale.volume-slider.horizontal > trough > highlight { min-height: %dpx; }\n"
            "scale.volume-slider.vertical > trough > highlight { min-width: %dpx; }\n"
            "scale.volume-slider > trough > slider { min-width: %dpx; min-height: %dpx; margin: %dpx; }\n",
            pad_sec, rad_sec,
            pad_sec, rad_sec, min_w_horiz,
            rad_album,
            fs_source, fs_title, fs_artist, fs_time,
            vol_pad, rad_sec,
            vol_icon_sz, vol_icon_sz,
            fs_vol_pct, vol_min_w,
            track_thick,
            knob_sz, knob_sz, knob_margin,
            track_thick, track_thick,
            track_thick, track_thick,
            knob_sz, knob_sz, knob_margin
        );
    }

    gtk_css_provider_load_from_string(global_scale_provider, css->str);
    g_string_free(css, TRUE);
}

static void apply_card_scale(AppState *state, gboolean reload_art) {
    if (!state || !state->layout) return;

    GdkMonitor *mon = layout_find_monitor(state->layout->monitor_name);
    gdouble s = layout_compute_effective_scale(state->layout, mon);
    if (mon) g_object_unref(mon);

    gint new_album_size = (gint)round(120.0 * s);
    if (new_album_size < 60) new_album_size = 60;
    gboolean album_size_changed = (new_album_size != state->album_size);
    state->album_size = new_album_size;

    apply_scale_css(state->layout->ui_scale, s, state->layout->glass_opacity);

    if (state->album_cover) {
        gtk_widget_set_size_request(state->album_cover, state->album_size, state->album_size);
    }
    if (state->progress_bar) {
        gint prog_w = (gint)round((state->layout->is_vertical ? 140.0 : 180.0) * s);
        gint prog_h = (gint)round(16.0 * s);
        gtk_widget_set_size_request(state->progress_bar, prog_w, prog_h);
    }
    if (state->expanded_section) {
        gtk_box_set_spacing(GTK_BOX(state->expanded_section),
                            (gint)round((state->layout->is_vertical ? 8.0 : 12.0) * s));
    }
    if (state->expanded_with_volume && !state->layout->is_vertical) {
        gtk_box_set_spacing(GTK_BOX(state->expanded_with_volume), (gint)round(8.0 * s));
    }
    if (state->volume) {
        volume_apply_scale(state->volume, s);
    }

    if (reload_art && album_size_changed && state->last_art_url && state->last_art_url[0] != '\0') {
        if (state->art_cancellable) {
            g_cancellable_cancel(state->art_cancellable);
            g_object_unref(state->art_cancellable);
        }
        state->art_cancellable = g_cancellable_new();
        fetch_album_art_async(state->last_art_url, state->album_size,
                              state->art_cancellable, on_album_art_loaded, state);
    }

    if (state->window) {
        gtk_widget_queue_resize(state->window);
    }
}

static void on_startup(GtkApplication *app, gpointer user_data) {
    (void)app;
    (void)user_data;
    reload_css();
}

// ========================================
// HELPER CALLBACKS
// ========================================

static gboolean re_enable_transitions(gpointer user_data) {
    AppState *state = (AppState *)user_data;
    state->re_enable_transitions_timer = 0;
    if (state->control_bar_container) {
        gtk_widget_remove_css_class(state->control_bar_container, "no-transition");
    }
    return G_SOURCE_REMOVE;
}

static gboolean delayed_reveal_window(gpointer user_data) {
    AppState *state = (AppState *)user_data;
    state->delayed_reveal_timer = 0;
    if (state->window_revealer) {
        gtk_revealer_set_reveal_child(GTK_REVEALER(state->window_revealer), TRUE);
    }
    return G_SOURCE_REMOVE;
}

static gboolean reconnect_player_cb(gpointer user_data) {
    AppState *state = (AppState *)user_data;
    state->reconnect_timer = 0;
    if (!state->current_player) {
        find_active_player(state);
    }
    return G_SOURCE_REMOVE;
}

// ========================================
// DYNAMIC ISLAND MORPH ANIMATION
// ========================================

static gboolean morph_animation_tick_callback(GtkWidget *widget,
                                              GdkFrameClock *frame_clock,
                                              gpointer user_data) {
    (void)widget;
    AppState *state = (AppState *)user_data;
    MorphAnimation *anim = &state->morph_anim;

    gint64 now = gdk_frame_clock_get_frame_time(frame_clock);
    if (anim->start_time < 0) {
        anim->start_time = now;
    }
    gint64 elapsed_us = now - anim->start_time;
    gdouble raw_progress = (gdouble)elapsed_us / (anim->duration_ms * 1000.0);

    if (raw_progress < 0.0) raw_progress = 0.0;
    if (raw_progress > 1.0) raw_progress = 1.0;

    gdouble eased_progress = apply_easing(raw_progress, state->morph_easing);

    gint current_width = anim->start_width +
                         (gint)((anim->end_width - anim->start_width) * eased_progress);
    gint current_height = anim->start_height +
                          (gint)((anim->end_height - anim->start_height) * eased_progress);
    gdouble current_viz_opacity = anim->start_viz_opacity +
                                  (anim->end_viz_opacity - anim->start_viz_opacity) * eased_progress;

    gtk_widget_set_size_request(state->control_bar_container, current_width, current_height);
    gtk_widget_queue_resize(state->control_bar_container);

    if (state->ghost_overlay) {
        if (anim->is_morphing_to_idle) {
            gdouble ghost_opacity = 1.0 - eased_progress;
            gtk_widget_set_opacity(state->ghost_prev_btn,   ghost_opacity);
            gtk_widget_set_opacity(state->ghost_play_btn,   ghost_opacity);
            gtk_widget_set_opacity(state->ghost_next_btn,   ghost_opacity);
            gtk_widget_set_opacity(state->ghost_expand_btn, ghost_opacity);
        } else if (eased_progress >= 0.98 && !gtk_widget_get_visible(state->prev_btn)) {
            gtk_widget_set_size_request(state->prev_btn,   state->button_size, state->button_size);
            gtk_widget_set_size_request(state->play_btn,   state->button_size, state->button_size);
            gtk_widget_set_size_request(state->next_btn,   state->button_size, state->button_size);
            gtk_widget_set_size_request(state->expand_btn, state->button_size, state->button_size);
            gtk_widget_set_opacity(state->prev_btn,   1.0);
            gtk_widget_set_opacity(state->play_btn,   1.0);
            gtk_widget_set_opacity(state->next_btn,   1.0);
            gtk_widget_set_opacity(state->expand_btn, 1.0);
            gtk_widget_set_visible(state->prev_btn,   TRUE);
            gtk_widget_set_visible(state->play_btn,   TRUE);
            gtk_widget_set_visible(state->next_btn,   TRUE);
            gtk_widget_set_visible(state->expand_btn, TRUE);
        }
    }

    if (state->visualizer) {
        gtk_widget_set_opacity(state->visualizer->container, current_viz_opacity);
        state->visualizer->fade_opacity = current_viz_opacity;
    } else if (state->vertical_display) {
        gtk_widget_set_opacity(state->vertical_display->container, current_viz_opacity);
    }

    if (raw_progress >= 1.0) {
        gtk_widget_set_size_request(state->control_bar_container,
                                    anim->end_width, anim->end_height);

        if (anim->is_morphing_to_idle) {
            gtk_widget_set_visible(state->prev_btn,   FALSE);
            gtk_widget_set_visible(state->play_btn,   FALSE);
            gtk_widget_set_visible(state->next_btn,   FALSE);
            gtk_widget_set_visible(state->expand_btn, FALSE);
            if (state->ghost_overlay) {
                gtk_widget_set_visible(state->ghost_overlay, FALSE);
            }
        } else {
            if (!gtk_widget_get_visible(state->prev_btn)) {
                gtk_widget_set_size_request(state->prev_btn,   state->button_size, state->button_size);
                gtk_widget_set_size_request(state->play_btn,   state->button_size, state->button_size);
                gtk_widget_set_size_request(state->next_btn,   state->button_size, state->button_size);
                gtk_widget_set_size_request(state->expand_btn, state->button_size, state->button_size);
                gtk_widget_set_opacity(state->prev_btn,   1.0);
                gtk_widget_set_opacity(state->play_btn,   1.0);
                gtk_widget_set_opacity(state->next_btn,   1.0);
                gtk_widget_set_opacity(state->expand_btn, 1.0);
                gtk_widget_set_visible(state->prev_btn,   TRUE);
                gtk_widget_set_visible(state->play_btn,   TRUE);
                gtk_widget_set_visible(state->next_btn,   TRUE);
                gtk_widget_set_visible(state->expand_btn, TRUE);
            }
            if (state->ghost_overlay) {
                gtk_widget_set_visible(state->ghost_overlay, FALSE);
            }
        }

        if (state->visualizer) {
            gtk_widget_set_opacity(state->visualizer->container, anim->end_viz_opacity);
            state->visualizer->fade_opacity = anim->end_viz_opacity;

            if (anim->end_viz_opacity < 0.01) {
                gtk_widget_set_visible(state->visualizer->container, FALSE);
                visualizer_pause(state->visualizer);
            } else if (anim->is_morphing_to_idle) {
                visualizer_start(state->visualizer);
            }
        } else if (state->vertical_display) {
            gtk_widget_set_opacity(state->vertical_display->container, anim->end_viz_opacity);

            if (anim->end_viz_opacity < 0.01) {
                state->vertical_display->is_showing = FALSE;
                gtk_widget_set_visible(state->vertical_display->container, FALSE);
            } else if (anim->is_morphing_to_idle) {
                state->vertical_display->is_showing = TRUE;
                update_position(state);
            }
        }

        gtk_widget_queue_resize(state->control_bar_container);

        if (state->re_enable_transitions_timer > 0) {
            g_source_remove(state->re_enable_transitions_timer);
        }
        state->re_enable_transitions_timer = g_timeout_add(16, re_enable_transitions, state);

        // Returning G_SOURCE_REMOVE automatically unregisters this tick callback
        state->morph_tick_id = 0;
        return G_SOURCE_REMOVE;
    }

    return G_SOURCE_CONTINUE;
}

static void on_revealer_transition_done(GObject *revealer_obj, GParamSpec *pspec, gpointer user_data) {
    (void)pspec;
    AppState *state = (AppState *)user_data;
    if (!gtk_revealer_get_child_revealed(GTK_REVEALER(revealer_obj))) {
        gdouble ui_s = state->layout->ui_scale;
        if (state->layout->is_vertical) {
            gtk_window_set_default_size(GTK_WINDOW(state->window), -1, (gint)round(60.0 * ui_s));
        } else {
            gtk_window_set_default_size(GTK_WINDOW(state->window), (gint)round(300.0 * ui_s), -1);
        }
        gtk_widget_queue_resize(state->window);
        trim_heap_memory();
    }
}

static void on_window_hide_complete(GObject *revealer, GParamSpec *pspec, gpointer user_data) {
    (void)revealer;
    (void)pspec;
    AppState *state = (AppState *)user_data;
    if (!gtk_revealer_get_child_revealed(GTK_REVEALER(state->window_revealer))) {
        gtk_widget_set_visible(state->window, FALSE);
    }
}

// ========================================
// ASYNC-SIGNAL-SAFE SIGNAL HANDLING
// ========================================

static gboolean on_sigusr1(gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (!state) return G_SOURCE_CONTINUE;

    state->is_visible = !state->is_visible;

    if (!state->is_visible) {
        if (state->is_idle_mode) {
            if (state->visualizer) {
                visualizer_hide(state->visualizer);
            }
            if (state->vertical_display) {
                vertical_display_hide(state->vertical_display);
            }
        }

        if (state->idle_timer > 0) {
            g_source_remove(state->idle_timer);
            state->idle_timer = 0;
        }

        if (state->is_expanded) {
            state->is_expanded = FALSE;
            gtk_revealer_set_reveal_child(GTK_REVEALER(state->revealer), FALSE);
        }
        gtk_revealer_set_reveal_child(GTK_REVEALER(state->window_revealer), FALSE);
    } else {
        gtk_widget_set_visible(state->window, TRUE);
        gtk_revealer_set_reveal_child(GTK_REVEALER(state->window_revealer), TRUE);

        if (state->is_idle_mode) {
            if (state->visualizer) {
                visualizer_show(state->visualizer);
            }
            if (state->vertical_display) {
                vertical_display_show(state->vertical_display);
            }
        }

        if (!state->is_expanded && !state->is_idle_mode) {
            if (state->layout->is_vertical && state->vertical_display &&
                state->layout->vertical_display_enabled &&
                state->layout->vertical_display_scroll_interval > 0) {
                state->idle_timer = g_timeout_add_seconds(
                    state->layout->vertical_display_scroll_interval,
                    enter_vertical_idle_mode, state);
            } else if (!state->layout->is_vertical && state->visualizer &&
                       state->layout->visualizer_enabled &&
                       state->layout->visualizer_idle_timeout > 0) {
                state->idle_timer = g_timeout_add_seconds(
                    state->layout->visualizer_idle_timeout,
                    enter_idle_mode, state);
            }
        }
    }

    return G_SOURCE_CONTINUE;
}

static gboolean on_sigusr2(gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (!state || !state->is_visible) return G_SOURCE_CONTINUE;

    if (state->is_idle_mode) {
        state->is_expanded = !state->is_expanded;

        if (!state->is_expanded && state->volume && state->volume->is_showing) {
            volume_hide(state->volume);
        }

        if (state->is_expanded) {
            if (state->idle_timer > 0) {
                g_source_remove(state->idle_timer);
                state->idle_timer = 0;
            }
            update_position(state);
        }

        const gchar *icon_name = layout_get_expand_icon(state->layout, state->is_expanded);
        gchar *icon_path = get_icon_path(icon_name);
        gtk_image_set_from_file(GTK_IMAGE(state->expand_icon), icon_path);
        free_path(icon_path);
        gtk_revealer_set_reveal_child(GTK_REVEALER(state->revealer), state->is_expanded);

        return G_SOURCE_CONTINUE;
    }

    on_expand_clicked(NULL, state);
    return G_SOURCE_CONTINUE;
}

static gboolean on_sighup(gpointer user_data) {
    AppState *state = (AppState *)user_data;
    g_print("Reloading theme CSS, card scale, Liquid Glass & custom icons (SIGHUP)...\n");
    reload_css();
    if (state && state->layout) {
        state->layout->card_scale = layout_load_card_scale_only();
        state->layout->liquid_glass = layout_load_liquid_glass_only();
        state->layout->glass_opacity = layout_load_glass_opacity_only();
        layout_reload_custom_icons(state->layout);
        apply_card_scale(state, TRUE);
        apply_liquid_glass(state);
        apply_control_icons(state);
    }
    return G_SOURCE_CONTINUE;
}

static gboolean on_sigterm(gpointer user_data) {
    AppState *state = (AppState *)user_data;
    if (state && state->app) {
        g_application_quit(G_APPLICATION(state->app));
    }
    // Keep source alive until on_shutdown() explicitly removes sigterm_id / sigint_id
    return G_SOURCE_CONTINUE;
}

// Async-signal-safe handler for SIGRTMIN / +1 / +2 / +3 (play / next / prev / volume)
static void rt_signal_handler(int sig) {
    if (rt_signal_pipe[1] < 0) return;

    int saved_errno = errno;
    char cmd = 0;
    if (sig == SIGRTMIN) {
        cmd = 'P';
    } else if (sig == SIGRTMIN + 1) {
        cmd = 'N';
    } else if (sig == SIGRTMIN + 2) {
        cmd = 'R';
    } else if (sig == SIGRTMIN + 3) {
        cmd = 'V';
    }

    if (cmd != 0) {
        ssize_t ignored = write(rt_signal_pipe[1], &cmd, 1);
        (void)ignored;
    }
    errno = saved_errno;
}

static gboolean on_rt_signal_pipe(gint fd, GIOCondition condition, gpointer user_data) {
    (void)condition;
    AppState *state = (AppState *)user_data;
    char buf[32];
    ssize_t n;

    while ((n = read(fd, buf, sizeof(buf))) > 0) {
        for (ssize_t i = 0; i < n; i++) {
            switch (buf[i]) {
                case 'P':
                    on_play_clicked(NULL, state);
                    break;
                case 'N':
                    on_next_clicked(NULL, state);
                    break;
                case 'R':
                    on_prev_clicked(NULL, state);
                    break;
                case 'V':
                    if (state->volume) {
                        if (!state->is_expanded) {
                            on_expand_clicked(NULL, state);
                        }
                        if (state->volume->is_showing) {
                            volume_hide(state->volume);
                        } else {
                            volume_show(state->volume);
                        }
                    }
                    break;
                default:
                    break;
            }
        }
    }

    return G_SOURCE_CONTINUE;
}

static void setup_rt_signals(AppState *state) {
    if (pipe(rt_signal_pipe) < 0) {
        g_warning("Failed to create signal pipe for media keybinds");
        return;
    }

    for (int i = 0; i < 2; i++) {
        int flags = fcntl(rt_signal_pipe[i], F_GETFL, 0);
        if (flags >= 0) fcntl(rt_signal_pipe[i], F_SETFL, flags | O_NONBLOCK);
        int fdflags = fcntl(rt_signal_pipe[i], F_GETFD, 0);
        if (fdflags >= 0) fcntl(rt_signal_pipe[i], F_SETFD, fdflags | FD_CLOEXEC);
    }

    state->rt_pipe_watch_id = g_unix_fd_add(
        rt_signal_pipe[0], G_IO_IN, on_rt_signal_pipe, state);

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = rt_signal_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;

    sigaction(SIGRTMIN,     &sa, NULL);
    sigaction(SIGRTMIN + 1, &sa, NULL);
    sigaction(SIGRTMIN + 2, &sa, NULL);
    sigaction(SIGRTMIN + 3, &sa, NULL);
}

// ========================================
// IDLE MODE TRANSITIONS
// ========================================

static void sync_ghost_button_icons(AppState *state) {
    if (!state->ghost_overlay) return;

    const gchar *play_custom = state->is_playing ? state->layout->icon_pause : state->layout->icon_play;
    const gchar *play_svg    = state->is_playing ? "pause.svg" : "play.svg";
    GtkWidget *ghost_play_icon = gtk_button_get_child(GTK_BUTTON(state->ghost_play_btn));
    set_button_icon(ghost_play_icon, play_custom, play_svg, state->button_icon_size);

    const gchar *expand_icon_name = layout_get_expand_icon(state->layout, state->is_expanded);
    gchar *expand_icon_path = get_icon_path(expand_icon_name);
    GtkWidget *ghost_expand_icon = gtk_button_get_child(GTK_BUTTON(state->ghost_expand_btn));
    gtk_image_set_from_file(GTK_IMAGE(ghost_expand_icon), expand_icon_path);
    free_path(expand_icon_path);
}

static gboolean enter_idle_mode(gpointer user_data) {
    AppState *state = (AppState *)user_data;

    if (state->is_idle_mode || !state->visualizer || !state->layout->visualizer_enabled) {
        state->idle_timer = 0;
        return G_SOURCE_REMOVE;
    }

    state->is_idle_mode = TRUE;

    if (state->morph_tick_id > 0) {
        gtk_widget_remove_tick_callback(state->control_bar_container, state->morph_tick_id);
        state->morph_tick_id = 0;
    }

    gdouble ui_s = state->layout->ui_scale;
    state->control_bar_width = gtk_widget_get_width(state->control_bar_container);
    state->control_bar_height = gtk_widget_get_height(state->control_bar_container);
    if (state->control_bar_width <= 0) state->control_bar_width = (gint)round(240.0 * ui_s);
    if (state->control_bar_height <= 0) state->control_bar_height = (gint)round(60.0 * ui_s);

    MorphAnimation *anim = &state->morph_anim;
    anim->start_time = -1;
    anim->duration_ms = 300;
    anim->is_morphing_to_idle = TRUE;

    gtk_widget_add_css_class(state->control_bar_container, "no-transition");

    if (state->ghost_overlay) {
        sync_ghost_button_icons(state);
        gtk_widget_set_visible(state->ghost_overlay, TRUE);
        gtk_widget_set_opacity(state->ghost_prev_btn,   1.0);
        gtk_widget_set_opacity(state->ghost_play_btn,   1.0);
        gtk_widget_set_opacity(state->ghost_next_btn,   1.0);
        gtk_widget_set_opacity(state->ghost_expand_btn, 1.0);
    }

    gtk_widget_set_visible(state->prev_btn,   FALSE);
    gtk_widget_set_visible(state->play_btn,   FALSE);
    gtk_widget_set_visible(state->next_btn,   FALSE);
    gtk_widget_set_visible(state->expand_btn, FALSE);
    gtk_widget_set_opacity(state->prev_btn,   0.0);
    gtk_widget_set_opacity(state->play_btn,   0.0);
    gtk_widget_set_opacity(state->next_btn,   0.0);
    gtk_widget_set_opacity(state->expand_btn, 0.0);

    anim->start_width = state->control_bar_width;
    anim->start_height = state->control_bar_height;
    anim->end_width = (gint)round(280.0 * ui_s);
    anim->end_height = (gint)round(32.0 * ui_s);

    anim->start_viz_opacity = gtk_widget_get_opacity(state->visualizer->container);
    anim->end_viz_opacity = 1.0;

    gtk_widget_set_visible(state->visualizer->container, TRUE);
    gtk_widget_set_opacity(state->visualizer->container, anim->start_viz_opacity);

    state->morph_tick_id = gtk_widget_add_tick_callback(
        state->control_bar_container,
        morph_animation_tick_callback,
        state,
        NULL
    );

    state->idle_timer = 0;
    return G_SOURCE_REMOVE;
}

static void exit_idle_mode(AppState *state) {
    if (!state->is_idle_mode || !state->visualizer) return;

    state->is_idle_mode = FALSE;

    // Immediately pause 60Hz visualizer updates & cork PA stream
    visualizer_pause(state->visualizer);

    if (state->morph_tick_id > 0) {
        gtk_widget_remove_tick_callback(state->control_bar_container, state->morph_tick_id);
        state->morph_tick_id = 0;
    }

    MorphAnimation *anim = &state->morph_anim;
    anim->start_time = -1;
    anim->duration_ms = 300;
    anim->is_morphing_to_idle = FALSE;

    gtk_widget_add_css_class(state->control_bar_container, "no-transition");

    if (state->ghost_overlay) {
        sync_ghost_button_icons(state);
        gtk_widget_set_opacity(state->ghost_prev_btn,   0.0);
        gtk_widget_set_opacity(state->ghost_play_btn,   0.0);
        gtk_widget_set_opacity(state->ghost_next_btn,   0.0);
        gtk_widget_set_opacity(state->ghost_expand_btn, 0.0);
    }

    anim->start_width = gtk_widget_get_width(state->control_bar_container);
    anim->start_height = gtk_widget_get_height(state->control_bar_container);
    anim->end_width = state->control_bar_width;
    anim->end_height = state->control_bar_height;

    anim->start_viz_opacity = gtk_widget_get_opacity(state->visualizer->container);
    anim->end_viz_opacity = 0.0;

    state->morph_tick_id = gtk_widget_add_tick_callback(
        state->control_bar_container,
        morph_animation_tick_callback,
        state,
        NULL
    );

    if (state->is_visible && !state->is_expanded && state->layout->visualizer_enabled &&
        state->layout->visualizer_idle_timeout > 0) {
        state->idle_timer = g_timeout_add_seconds(state->layout->visualizer_idle_timeout,
                                                  enter_idle_mode, state);
    }
}

static gboolean enter_vertical_idle_mode(gpointer user_data) {
    AppState *state = (AppState *)user_data;

    if (state->is_idle_mode || !state->is_visible || state->is_expanded ||
        !state->layout->is_vertical || !state->vertical_display) {
        state->idle_timer = 0;
        return G_SOURCE_REMOVE;
    }

    state->is_idle_mode = TRUE;

    if (state->volume && state->volume->is_showing) {
        volume_hide(state->volume);
    }

    if (state->morph_tick_id > 0) {
        gtk_widget_remove_tick_callback(state->control_bar_container, state->morph_tick_id);
        state->morph_tick_id = 0;
    }

    gdouble ui_s = state->layout->ui_scale;
    state->control_bar_width = gtk_widget_get_width(state->control_bar_container);
    state->control_bar_height = gtk_widget_get_height(state->control_bar_container);
    if (state->control_bar_width <= 0) state->control_bar_width = (gint)round(70.0 * ui_s);
    if (state->control_bar_height <= 0) state->control_bar_height = (gint)round(240.0 * ui_s);

    MorphAnimation *anim = &state->morph_anim;
    anim->start_time = -1;
    anim->duration_ms = 300;
    anim->is_morphing_to_idle = TRUE;

    gtk_widget_add_css_class(state->control_bar_container, "no-transition");

    if (state->ghost_overlay) {
        sync_ghost_button_icons(state);
        gtk_widget_set_visible(state->ghost_overlay, TRUE);
        gtk_widget_set_opacity(state->ghost_prev_btn,   1.0);
        gtk_widget_set_opacity(state->ghost_play_btn,   1.0);
        gtk_widget_set_opacity(state->ghost_next_btn,   1.0);
        gtk_widget_set_opacity(state->ghost_expand_btn, 1.0);
    }

    gtk_widget_set_visible(state->prev_btn,   FALSE);
    gtk_widget_set_visible(state->play_btn,   FALSE);
    gtk_widget_set_visible(state->next_btn,   FALSE);
    gtk_widget_set_visible(state->expand_btn, FALSE);
    gtk_widget_set_opacity(state->prev_btn,   0.0);
    gtk_widget_set_opacity(state->play_btn,   0.0);
    gtk_widget_set_opacity(state->next_btn,   0.0);
    gtk_widget_set_opacity(state->expand_btn, 0.0);

    anim->start_width = state->control_bar_width;
    anim->start_height = state->control_bar_height;
    anim->end_width = (gint)round(32.0 * ui_s);
    anim->end_height = (gint)round(280.0 * ui_s);

    anim->start_viz_opacity = gtk_widget_get_opacity(state->vertical_display->container);
    anim->end_viz_opacity = 1.0;

    state->vertical_display->is_showing = TRUE;
    gtk_widget_set_visible(state->vertical_display->container, TRUE);
    gtk_widget_set_opacity(state->vertical_display->container, anim->start_viz_opacity);
    vertical_display_start_scroll(state->vertical_display);

    state->morph_tick_id = gtk_widget_add_tick_callback(
        state->control_bar_container,
        morph_animation_tick_callback,
        state,
        NULL
    );

    state->idle_timer = 0;
    return G_SOURCE_REMOVE;
}

static void exit_vertical_idle_mode(AppState *state) {
    if (!state->is_idle_mode || !state->vertical_display) return;

    state->is_idle_mode = FALSE;
    state->vertical_display->is_showing = FALSE;

    if (state->morph_tick_id > 0) {
        gtk_widget_remove_tick_callback(state->control_bar_container, state->morph_tick_id);
        state->morph_tick_id = 0;
    }

    MorphAnimation *anim = &state->morph_anim;
    anim->start_time = -1;
    anim->duration_ms = 300;
    anim->is_morphing_to_idle = FALSE;

    gtk_widget_add_css_class(state->control_bar_container, "no-transition");

    if (state->ghost_overlay) {
        sync_ghost_button_icons(state);
        gtk_widget_set_opacity(state->ghost_prev_btn,   0.0);
        gtk_widget_set_opacity(state->ghost_play_btn,   0.0);
        gtk_widget_set_opacity(state->ghost_next_btn,   0.0);
        gtk_widget_set_opacity(state->ghost_expand_btn, 0.0);
    }

    anim->start_width = gtk_widget_get_width(state->control_bar_container);
    anim->start_height = gtk_widget_get_height(state->control_bar_container);
    anim->end_width = state->control_bar_width;
    anim->end_height = state->control_bar_height;

    anim->start_viz_opacity = gtk_widget_get_opacity(state->vertical_display->container);
    anim->end_viz_opacity = 0.0;

    state->morph_tick_id = gtk_widget_add_tick_callback(
        state->control_bar_container,
        morph_animation_tick_callback,
        state,
        NULL
    );

    if (state->is_visible && !state->is_expanded && state->layout->is_vertical &&
        state->vertical_display && state->layout->vertical_display_enabled &&
        state->layout->vertical_display_scroll_interval > 0) {
        state->idle_timer = g_timeout_add_seconds(state->layout->vertical_display_scroll_interval,
                                                  enter_vertical_idle_mode, state);
    }
}

static void reset_idle_timer(AppState *state) {
    if (state->idle_timer > 0) {
        g_source_remove(state->idle_timer);
        state->idle_timer = 0;
    }

    if (state->is_idle_mode) {
        if (state->layout->is_vertical && state->vertical_display) {
            exit_vertical_idle_mode(state);
        } else {
            exit_idle_mode(state);
        }
        return;
    }

    if (state->is_visible && !state->is_expanded) {
        if (state->layout->is_vertical && state->vertical_display &&
            state->layout->vertical_display_enabled &&
            state->layout->vertical_display_scroll_interval > 0) {
            state->idle_timer = g_timeout_add_seconds(state->layout->vertical_display_scroll_interval,
                                                      enter_vertical_idle_mode, state);
        } else if (!state->layout->is_vertical && state->visualizer &&
                   state->layout->visualizer_enabled &&
                   state->layout->visualizer_idle_timeout > 0) {
            state->idle_timer = g_timeout_add_seconds(state->layout->visualizer_idle_timeout,
                                                      enter_idle_mode, state);
        }
    }
}

static void on_mouse_motion(GtkEventControllerMotion *controller,
                            gdouble x, gdouble y,
                            gpointer user_data) {
    (void)controller;
    (void)x;
    (void)y;
    AppState *state = (AppState *)user_data;
    reset_idle_timer(state);
}

// ========================================
// MPRIS & PLAYBACK STATE
// ========================================

static gint64 get_variant_as_int64(GVariant *value) {
    if (value == NULL) return 0;
    if (g_variant_is_of_type(value, G_VARIANT_TYPE_INT64)) return g_variant_get_int64(value);
    if (g_variant_is_of_type(value, G_VARIANT_TYPE_UINT64)) return (gint64)g_variant_get_uint64(value);
    if (g_variant_is_of_type(value, G_VARIANT_TYPE_INT32)) return (gint64)g_variant_get_int32(value);
    if (g_variant_is_of_type(value, G_VARIANT_TYPE_UINT32)) return (gint64)g_variant_get_uint32(value);
    if (g_variant_is_of_type(value, G_VARIANT_TYPE_DOUBLE)) return (gint64)g_variant_get_double(value);
    return 0;
}

static gboolean update_position_tick(gpointer user_data) {
    AppState *state = (AppState *)user_data;

    // Skip D-Bus polling when paused, hidden, or nothing displaying time/progress is visible
    if (!state->is_playing || !state->is_visible || !state->mpris_proxy) {
        return G_SOURCE_CONTINUE;
    }

    gboolean needs_position = state->is_expanded ||
                              (state->vertical_display && state->is_idle_mode);
    if (needs_position) {
        update_position(state);
    }

    return G_SOURCE_CONTINUE;
}

static gboolean clear_seeking_flag(gpointer user_data) {
    AppState *state = (AppState *)user_data;
    state->clear_seeking_timer = 0;
    state->is_seeking = FALSE;
    return G_SOURCE_REMOVE;
}

static void perform_seek(AppState *state, gdouble fraction) {
    if (!state->mpris_proxy) return;

    GVariant *metadata = g_dbus_proxy_get_cached_property(state->mpris_proxy, "Metadata");
    if (!metadata) return;

    gint64 length = 0;
    const gchar *track_id = NULL;
    GVariantIter iter;
    gchar *key;
    GVariant *val;

    g_variant_iter_init(&iter, metadata);
    while (g_variant_iter_loop(&iter, "{sv}", &key, &val)) {
        if (g_strcmp0(key, "mpris:length") == 0) {
            length = get_variant_as_int64(val);
        } else if (g_strcmp0(key, "mpris:trackid") == 0) {
            if (g_variant_is_of_type(val, G_VARIANT_TYPE_OBJECT_PATH) ||
                g_variant_is_of_type(val, G_VARIANT_TYPE_STRING)) {
                track_id = g_variant_get_string(val, NULL);
            }
        }
    }

    if (length > 0 && track_id && g_variant_is_object_path(track_id)) {
        gint64 target_position = (gint64)(fraction * length);
        g_dbus_proxy_call(state->mpris_proxy, "SetPosition",
            g_variant_new("(ox)", track_id, target_position),
            G_DBUS_CALL_FLAGS_NONE, -1, NULL, NULL, NULL);
    }
    g_variant_unref(metadata);
}

static gboolean on_change_value(GtkRange *range, GtkScrollType scroll, gdouble value, gpointer user_data) {
    (void)range;
    (void)scroll;
    AppState *state = (AppState *)user_data;
    state->is_seeking = TRUE;

    if (state->mpris_proxy) {
        GVariant *metadata = g_dbus_proxy_get_cached_property(state->mpris_proxy, "Metadata");
        if (metadata) {
            gint64 length = 0;
            GVariantIter iter;
            gchar *key;
            GVariant *val;

            g_variant_iter_init(&iter, metadata);
            while (g_variant_iter_loop(&iter, "{sv}", &key, &val)) {
                if (g_strcmp0(key, "mpris:length") == 0) {
                    length = get_variant_as_int64(val);
                    break;
                }
            }
            g_variant_unref(metadata);

            if (length > 0) {
                gint64 target_pos = (gint64)(value * length);
                gint64 pos_seconds = target_pos / 1000000;
                gint64 len_seconds = length / 1000000;
                gint64 rem_seconds = len_seconds - pos_seconds;

                char time_str[32];
                if (rem_seconds >= 0) {
                    snprintf(time_str, sizeof(time_str), "-%" G_GINT64_FORMAT ":%02" G_GINT64_FORMAT,
                             rem_seconds / 60, rem_seconds % 60);
                } else {
                    snprintf(time_str, sizeof(time_str), "%" G_GINT64_FORMAT ":%02" G_GINT64_FORMAT,
                             pos_seconds / 60, pos_seconds % 60);
                }
                gtk_label_set_text(GTK_LABEL(state->time_remaining), time_str);
            }
        }
    }

    return FALSE;  // Allow GTK to apply the slider value change
}

static gboolean on_button_release_event(GtkWidget *widget, GdkEvent *event, gpointer user_data) {
    (void)widget;
    AppState *state = (AppState *)user_data;

    if (gdk_event_get_event_type(event) != GDK_BUTTON_RELEASE) {
        return FALSE;
    }

    gdouble value = gtk_range_get_value(GTK_RANGE(state->progress_bar));
    perform_seek(state, value);

    if (state->clear_seeking_timer > 0) {
        g_source_remove(state->clear_seeking_timer);
    }
    state->clear_seeking_timer = g_timeout_add(500, clear_seeking_flag, state);

    return FALSE;
}

static void on_position_received(GObject *source_object, GAsyncResult *res, gpointer user_data) {
    AppState *state = (AppState *)user_data;
    GError *error = NULL;

    GVariant *position_container = g_dbus_proxy_call_finish(G_DBUS_PROXY(source_object), res, &error);
    if (error) {
        g_error_free(error);
        return;
    }

    if (!state->mpris_proxy || G_DBUS_PROXY(source_object) != state->mpris_proxy) {
        g_variant_unref(position_container);
        return;
    }

    GVariant *position_val_wrapped = NULL;
    g_variant_get(position_container, "(v)", &position_val_wrapped);
    gint64 position = get_variant_as_int64(position_val_wrapped);
    if (position_val_wrapped) g_variant_unref(position_val_wrapped);
    g_variant_unref(position_container);

    gint64 length = 0;
    GVariant *metadata_var = g_dbus_proxy_get_cached_property(state->mpris_proxy, "Metadata");
    if (metadata_var) {
        GVariantIter iter;
        gchar *key;
        GVariant *val;
        g_variant_iter_init(&iter, metadata_var);
        while (g_variant_iter_loop(&iter, "{sv}", &key, &val)) {
            if (g_strcmp0(key, "mpris:length") == 0) {
                length = get_variant_as_int64(val);
                break;
            }
        }
        g_variant_unref(metadata_var);
    }

    char time_str[32];
    double fraction = 0.0;
    gint64 pos_seconds = (position > 0) ? (position / 1000000) : 0;

    if (length > 0) {
        gint64 len_seconds = length / 1000000;
        gint64 rem_seconds = len_seconds - pos_seconds;
        if (rem_seconds < 0) rem_seconds = 0;
        snprintf(time_str, sizeof(time_str), "-%" G_GINT64_FORMAT ":%02" G_GINT64_FORMAT,
                 rem_seconds / 60, rem_seconds % 60);
        fraction = (double)position / (double)length;
    } else {
        snprintf(time_str, sizeof(time_str), "%" G_GINT64_FORMAT ":%02" G_GINT64_FORMAT,
                 pos_seconds / 60, pos_seconds % 60);
        fraction = 0.0;
    }

    if (fraction > 1.0) fraction = 1.0;
    if (fraction < 0.0) fraction = 0.0;

    gtk_label_set_text(GTK_LABEL(state->time_remaining), time_str);
    g_signal_handlers_block_by_func(state->progress_bar, on_change_value, state);
    gtk_range_set_value(GTK_RANGE(state->progress_bar), fraction);
    g_signal_handlers_unblock_by_func(state->progress_bar, on_change_value, state);

    if (state->vertical_display) {
        vertical_display_update_position(state->vertical_display, position, length);
    }
}

static void update_position(AppState *state) {
    if (state->is_seeking || !state->mpris_proxy) return;

    g_dbus_proxy_call(
        state->mpris_proxy,
        "org.freedesktop.DBus.Properties.Get",
        g_variant_new("(ss)", "org.mpris.MediaPlayer2.Player", "Position"),
        G_DBUS_CALL_FLAGS_NONE,
        -1,
        state->dbus_cancellable,
        on_position_received,
        state
    );
}

static void on_album_art_loaded(GdkPixbuf *pixbuf, gpointer user_data) {
    AppState *state = (AppState *)user_data;

    g_clear_object(&state->cached_art_pixbuf);
    if (!pixbuf) {
        clear_album_art_container(state->album_cover);
        if (state->notification && state->notification->album_cover) {
            clear_album_art_container(state->notification->album_cover);
        }
        return;
    }

    state->cached_art_pixbuf = g_object_ref(pixbuf);
    set_album_art_pixbuf(pixbuf, state->album_cover, state->album_size);

    if (state->notification && state->notification->album_cover) {
        set_album_art_pixbuf(pixbuf, state->notification->album_cover, state->notification->album_size);
    }
}

static gint notification_retry_count = 0;
#define MAX_NOTIFICATION_RETRIES 5

static gboolean show_pending_notification(gpointer user_data) {
    AppState *state = (AppState *)user_data;
    gboolean has_title = state->pending_title && state->pending_title[0] != '\0';
    gboolean has_artist = state->pending_artist && state->pending_artist[0] != '\0';

    if (!has_title || !has_artist) {
        notification_retry_count++;
        if (notification_retry_count < MAX_NOTIFICATION_RETRIES) {
            state->notification_timer = g_timeout_add(200, show_pending_notification, state);
            return G_SOURCE_REMOVE;
        }
    } else if (state->notification) {
        if (state->cached_art_pixbuf && state->notification->album_cover) {
            set_album_art_pixbuf(state->cached_art_pixbuf,
                                 state->notification->album_cover,
                                 state->notification->album_size);
        }
        notification_show(state->notification, state->pending_title,
                          state->pending_artist, state->pending_art_url, "Now Playing");
    }

    g_clear_pointer(&state->pending_title, g_free);
    g_clear_pointer(&state->pending_artist, g_free);
    g_clear_pointer(&state->pending_art_url, g_free);
    state->notification_timer = 0;
    notification_retry_count = 0;

    return G_SOURCE_REMOVE;
}

static void update_metadata(AppState *state) {
    if (!state->mpris_proxy) return;
    GVariant *metadata = g_dbus_proxy_get_cached_property(state->mpris_proxy, "Metadata");
    if (!metadata) return;

    GVariantIter iter;
    GVariant *value;
    gchar *key;
    gchar *title = NULL;
    gchar *artist = NULL;
    gchar *art_url = NULL;
    gchar *track_id = NULL;

    g_variant_iter_init(&iter, metadata);
    while (g_variant_iter_loop(&iter, "{sv}", &key, &value)) {
        if (g_strcmp0(key, "xesam:title") == 0) {
            if (g_variant_is_of_type(value, G_VARIANT_TYPE_STRING)) {
                g_free(title);
                title = g_strdup(g_variant_get_string(value, NULL));
            }
        } else if (g_strcmp0(key, "xesam:artist") == 0) {
            if (g_variant_is_of_type(value, G_VARIANT_TYPE_STRING_ARRAY)) {
                gsize length = 0;
                const gchar **artists = g_variant_get_strv(value, &length);
                if (length > 0 && artists[0]) {
                    g_free(artist);
                    artist = g_strdup(artists[0]);
                }
                g_free(artists);
            }
        } else if (g_strcmp0(key, "mpris:artUrl") == 0) {
            if (g_variant_is_of_type(value, G_VARIANT_TYPE_STRING)) {
                g_free(art_url);
                art_url = g_strdup(g_variant_get_string(value, NULL));
            }
        } else if (g_strcmp0(key, "mpris:trackid") == 0) {
            if (g_variant_is_of_type(value, G_VARIANT_TYPE_OBJECT_PATH) ||
                g_variant_is_of_type(value, G_VARIANT_TYPE_STRING)) {
                g_free(track_id);
                track_id = g_strdup(g_variant_get_string(value, NULL));
            }
        }
    }

    gboolean track_changed = FALSE;
    if (track_id && state->last_track_id) {
        track_changed = (g_strcmp0(track_id, state->last_track_id) != 0);
    } else if (track_id && !state->last_track_id) {
        track_changed = TRUE;
    }

    if (track_id) {
        g_free(state->last_track_id);
        state->last_track_id = g_strdup(track_id);
    }

    // Fetch album art ONCE (async for http/https) only when art_url changed
    if (g_strcmp0(art_url, state->last_art_url) != 0) {
        if (state->art_cancellable) {
            g_cancellable_cancel(state->art_cancellable);
            g_object_unref(state->art_cancellable);
        }
        state->art_cancellable = g_cancellable_new();

        g_free(state->last_art_url);
        state->last_art_url = g_strdup(art_url);
        g_clear_object(&state->cached_art_pixbuf);

        clear_album_art_container(state->album_cover);
        if (state->notification && state->notification->album_cover) {
            clear_album_art_container(state->notification->album_cover);
        }

        if (art_url && art_url[0] != '\0') {
            fetch_album_art_async(art_url, state->album_size, state->art_cancellable, on_album_art_loaded, state);
        }
    }

    // Handle notifications (including split-burst metadata updates while pending)
    if (state->layout->notifications_enabled && state->layout->now_playing_enabled &&
        state->notification) {
        if (track_changed) {
            if (state->notification_timer > 0) {
                g_source_remove(state->notification_timer);
                state->notification_timer = 0;
            }
            notification_retry_count = 0;
            g_free(state->pending_title);
            g_free(state->pending_artist);
            g_free(state->pending_art_url);
            state->pending_title = g_strdup(title);
            state->pending_artist = g_strdup(artist);
            state->pending_art_url = g_strdup(art_url);
            state->notification_timer = g_timeout_add(300, show_pending_notification, state);
        } else if (state->notification_timer > 0) {
            // Second burst arrived for the same track before notification fired
            if (title && title[0] != '\0') {
                g_free(state->pending_title);
                state->pending_title = g_strdup(title);
            }
            if (artist && artist[0] != '\0') {
                g_free(state->pending_artist);
                state->pending_artist = g_strdup(artist);
            }
            if (art_url && art_url[0] != '\0') {
                g_free(state->pending_art_url);
                state->pending_art_url = g_strdup(art_url);
            }
        }
    }

    if (title && title[0] != '\0') {
        gtk_label_set_text(GTK_LABEL(state->track_title), title);
    } else {
        gtk_label_set_text(GTK_LABEL(state->track_title), "No Track Playing");
    }

    if (artist && artist[0] != '\0') {
        gtk_label_set_text(GTK_LABEL(state->artist_label), artist);
    } else {
        gtk_label_set_text(GTK_LABEL(state->artist_label), "Unknown Artist");
    }

    if (state->vertical_display && (title || artist)) {
        vertical_display_update_track(state->vertical_display, title, artist);
    }

    g_free(title);
    g_free(artist);
    g_free(art_url);
    g_free(track_id);
    g_variant_unref(metadata);

    update_position(state);
}

static void update_playback_status(AppState *state) {
    if (!state->mpris_proxy) return;
    GVariant *status_var = g_dbus_proxy_get_cached_property(state->mpris_proxy, "PlaybackStatus");
    if (status_var) {
        const gchar *status = g_variant_get_string(status_var, NULL);
        gboolean was_playing = state->is_playing;
        state->is_playing = (g_strcmp0(status, "Playing") == 0);

        const gchar *play_custom = state->is_playing ? state->layout->icon_pause : state->layout->icon_play;
        const gchar *play_svg    = state->is_playing ? "pause.svg" : "play.svg";
        set_button_icon(state->play_icon, play_custom, play_svg, state->button_icon_size);

        if (state->vertical_display && was_playing != state->is_playing) {
            vertical_display_set_paused(state->vertical_display, !state->is_playing);
        }

        if (state->is_playing && !was_playing) {
            update_position(state);
        }

        g_variant_unref(status_var);
    }
}

static void on_properties_changed(GDBusProxy *proxy, GVariant *changed_properties,
                                  GStrv invalidated_properties, gpointer user_data) {
    (void)proxy;
    (void)invalidated_properties;
    AppState *state = (AppState *)user_data;

    if (!changed_properties) {
        update_metadata(state);
        update_playback_status(state);
        return;
    }

    GVariant *meta_val = g_variant_lookup_value(changed_properties, "Metadata", NULL);
    if (meta_val) {
        g_variant_unref(meta_val);
        update_metadata(state);
    }

    GVariant *status_val = g_variant_lookup_value(changed_properties, "PlaybackStatus", NULL);
    if (status_val) {
        g_variant_unref(status_val);
        update_playback_status(state);
    }
}

static void update_player_identity(AppState *state, const gchar *bus_name) {
    if (!bus_name) return;

    GError *error = NULL;
    GDBusProxy *player_proxy = g_dbus_proxy_new_for_bus_sync(
        G_BUS_TYPE_SESSION, G_DBUS_PROXY_FLAGS_DO_NOT_CONNECT_SIGNALS, NULL,
        bus_name, "/org/mpris/MediaPlayer2",
        "org.mpris.MediaPlayer2", NULL, &error);

    if (player_proxy && !error) {
        GVariant *identity = g_dbus_proxy_get_cached_property(player_proxy, "Identity");
        if (identity) {
            gtk_label_set_text(GTK_LABEL(state->source_label),
                               g_variant_get_string(identity, NULL));
            g_variant_unref(identity);
        }
        g_object_unref(player_proxy);
    } else {
        g_clear_error(&error);
    }
}

static void on_player_name_changed(GDBusConnection *connection,
                                   const gchar *sender_name,
                                   const gchar *object_path,
                                   const gchar *interface_name,
                                   const gchar *signal_name,
                                   GVariant *parameters,
                                   gpointer user_data) {
    (void)connection;
    (void)sender_name;
    (void)object_path;
    (void)interface_name;
    (void)signal_name;
    AppState *state = (AppState *)user_data;

    const gchar *name = NULL;
    const gchar *old_owner = NULL;
    const gchar *new_owner = NULL;
    g_variant_get(parameters, "(&s&s&s)", &name, &old_owner, &new_owner);

    if (state->current_player && g_strcmp0(name, state->current_player) == 0) {
        if (new_owner[0] == '\0') {
            g_print("⚠ Player disappeared: %s\n", state->current_player);

            g_clear_object(&state->mpris_proxy);
            if (state->volume) {
                volume_set_proxy(state->volume, NULL);
            }
            g_clear_pointer(&state->current_player, g_free);
            g_clear_pointer(&state->last_track_id, g_free);
            g_clear_pointer(&state->last_art_url, g_free);
            g_clear_object(&state->cached_art_pixbuf);
            state->is_playing = FALSE;

            gtk_label_set_text(GTK_LABEL(state->track_title), "No Player");
            gtk_label_set_text(GTK_LABEL(state->artist_label), "Waiting for music...");
            gtk_label_set_text(GTK_LABEL(state->source_label), "");
            clear_album_art_container(state->album_cover);

            if (state->reconnect_timer > 0) {
                g_source_remove(state->reconnect_timer);
            }
            state->reconnect_timer = g_timeout_add_seconds(2, reconnect_player_cb, state);
        }
    } else if (!state->current_player && g_str_has_prefix(name, "org.mpris.MediaPlayer2.")) {
        if (new_owner[0] != '\0') {
            g_print("✓ New player detected: %s\n", name);
            find_active_player(state);
        }
    }
}

static void connect_to_player(AppState *state, const gchar *bus_name) {
    g_clear_object(&state->mpris_proxy);
    if (state->volume) {
        volume_set_proxy(state->volume, NULL);
    }
    g_clear_pointer(&state->current_player, g_free);

    GError *error = NULL;
    GDBusProxy *proxy = g_dbus_proxy_new_for_bus_sync(
        G_BUS_TYPE_SESSION, G_DBUS_PROXY_FLAGS_NONE, NULL, bus_name,
        "/org/mpris/MediaPlayer2", "org.mpris.MediaPlayer2.Player", NULL, &error);

    if (error || !proxy) {
        g_printerr("Failed to connect to %s: %s\n", bus_name,
                   error ? error->message : "Unknown error");
        g_clear_error(&error);
        g_clear_object(&proxy);
        return;
    }

    state->mpris_proxy = proxy;
    state->current_player = g_strdup(bus_name);

    if (state->volume) {
        volume_set_proxy(state->volume, state->mpris_proxy);
    }

    g_signal_connect(state->mpris_proxy, "g-properties-changed",
                     G_CALLBACK(on_properties_changed), state);

    // Fetch player identity once on connect (not on every property change)
    update_player_identity(state, bus_name);
    update_metadata(state);
    update_playback_status(state);

    g_print("Connected to player: %s\n", bus_name);
}

static void find_active_player(AppState *state) {
    GError *error = NULL;
    GDBusProxy *dbus_proxy = g_dbus_proxy_new_for_bus_sync(
        G_BUS_TYPE_SESSION, G_DBUS_PROXY_FLAGS_DO_NOT_LOAD_PROPERTIES | G_DBUS_PROXY_FLAGS_DO_NOT_CONNECT_SIGNALS,
        NULL, "org.freedesktop.DBus", "/org/freedesktop/DBus",
        "org.freedesktop.DBus", NULL, &error);

    if (error || !dbus_proxy) {
        g_clear_error(&error);
        g_clear_object(&dbus_proxy);
        return;
    }

    GVariant *result = g_dbus_proxy_call_sync(dbus_proxy, "ListNames", NULL,
                                              G_DBUS_CALL_FLAGS_NONE, -1, NULL, &error);
    if (error || !result) {
        g_clear_error(&error);
        g_object_unref(dbus_proxy);
        return;
    }

    GVariantIter *iter = NULL;
    g_variant_get(result, "(as)", &iter);

    GPtrArray *available_players = g_ptr_array_new_with_free_func(g_free);
    const gchar *name = NULL;
    while (g_variant_iter_loop(iter, "&s", &name)) {
        if (g_str_has_prefix(name, "org.mpris.MediaPlayer2.")) {
            g_ptr_array_add(available_players, g_strdup(name));
        }
    }
    g_variant_iter_free(iter);
    g_variant_unref(result);

    if (available_players->len == 0) {
        g_ptr_array_free(available_players, TRUE);
        g_object_unref(dbus_proxy);
        return;
    }

    const gchar *selected_player = NULL;

    if (state->layout->player_preference && state->layout->player_preference_count > 0) {
        for (gint i = 0; i < state->layout->player_preference_count; i++) {
            const gchar *pref = state->layout->player_preference[i];

            for (guint j = 0; j < available_players->len; j++) {
                const gchar *bus_name = g_ptr_array_index(available_players, j);
                const gchar *player_name = bus_name + strlen("org.mpris.MediaPlayer2.");

                if (g_ascii_strcasecmp(player_name, pref) == 0 ||
                    g_str_has_prefix(player_name, pref)) {
                    selected_player = bus_name;
                    break;
                }
            }

            if (selected_player) break;
        }
    } else {
        selected_player = g_ptr_array_index(available_players, 0);
    }

    if (selected_player) {
        connect_to_player(state, selected_player);
    }

    g_ptr_array_free(available_players, TRUE);
    g_object_unref(dbus_proxy);
}

// ========================================
// UI BUTTON CALLBACKS
// ========================================

static void on_play_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    AppState *state = (AppState *)user_data;
    if (!state->mpris_proxy) {
        find_active_player(state);
        return;
    }
    g_dbus_proxy_call(state->mpris_proxy, "PlayPause", NULL,
                      G_DBUS_CALL_FLAGS_NONE, -1, NULL, NULL, NULL);
}

static void on_next_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    AppState *state = (AppState *)user_data;
    if (!state->mpris_proxy) return;

    if (state->vertical_display) {
        vertical_display_notify_skip(state->vertical_display);
    }

    g_dbus_proxy_call(state->mpris_proxy, "Next", NULL,
                      G_DBUS_CALL_FLAGS_NONE, -1, NULL, NULL, NULL);
}

static void on_prev_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    AppState *state = (AppState *)user_data;
    if (!state->mpris_proxy) return;

    if (state->vertical_display) {
        vertical_display_notify_skip(state->vertical_display);
    }

    g_dbus_proxy_call(state->mpris_proxy, "Previous", NULL,
                      G_DBUS_CALL_FLAGS_NONE, -1, NULL, NULL, NULL);
}

static void on_expand_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    AppState *state = (AppState *)user_data;

    if (state->morph_tick_id > 0) {
        return;
    }

    if (state->is_idle_mode) {
        if (state->layout->is_vertical && state->vertical_display) {
            exit_vertical_idle_mode(state);
        } else {
            exit_idle_mode(state);
        }
        return;
    }

    state->is_expanded = !state->is_expanded;

    if (!state->is_expanded && state->volume && state->volume->is_showing) {
        volume_hide(state->volume);
    }

    const gchar *icon_name = layout_get_expand_icon(state->layout, state->is_expanded);
    gchar *icon_path = get_icon_path(icon_name);
    gtk_image_set_from_file(GTK_IMAGE(state->expand_icon), icon_path);
    free_path(icon_path);
    gtk_revealer_set_reveal_child(GTK_REVEALER(state->revealer), state->is_expanded);

    if (state->is_expanded) {
        if (state->idle_timer > 0) {
            g_source_remove(state->idle_timer);
            state->idle_timer = 0;
        }
        update_position(state);
    } else if (state->is_visible) {
        if (state->layout->is_vertical && state->vertical_display &&
            state->layout->vertical_display_enabled &&
            state->layout->vertical_display_scroll_interval > 0) {
            state->idle_timer = g_timeout_add_seconds(
                state->layout->vertical_display_scroll_interval,
                enter_vertical_idle_mode, state);
        } else if (!state->layout->is_vertical && state->visualizer &&
                   state->layout->visualizer_enabled &&
                   state->layout->visualizer_idle_timeout > 0) {
            state->idle_timer = g_timeout_add_seconds(
                state->layout->visualizer_idle_timeout,
                enter_idle_mode, state);
        }
    }
}

static void on_album_double_click(GtkGestureClick *gesture,
                                  int n_press,
                                  double x, double y,
                                  gpointer user_data) {
    (void)gesture;
    (void)x;
    (void)y;
    AppState *state = (AppState *)user_data;

    if (n_press == 2 && state->volume) {
        if (state->volume->is_showing) {
            volume_hide(state->volume);
        } else {
            volume_show(state->volume);
        }
    }
}

static void on_volume_visibility_changed(GObject *revealer, GParamSpec *pspec, gpointer user_data) {
    (void)revealer;
    (void)pspec;
    AppState *state = (AppState *)user_data;

    if (!state->layout->is_vertical && state->expanded_with_volume) {
        gtk_widget_queue_resize(state->expanded_with_volume);
        gtk_widget_queue_allocate(state->expanded_with_volume);
    }
}

// ========================================
// APPLICATION LIFECYCLE
// ========================================

static void create_ghost_overlay(AppState *state, GtkWidget *overlay, GtkOrientation orientation) {
    gdouble ui_s = state->layout->ui_scale;
    GtkWidget *ghost_box = gtk_box_new(orientation, (gint)round(8.0 * ui_s));
    state->ghost_overlay = ghost_box;
    gtk_widget_add_css_class(ghost_box, "control-bar");
    gtk_widget_set_halign(ghost_box, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(ghost_box, GTK_ALIGN_CENTER);
    gtk_widget_set_can_target(ghost_box, FALSE);

    state->ghost_prev_btn   = gtk_button_new();
    state->ghost_play_btn   = gtk_button_new();
    state->ghost_next_btn   = gtk_button_new();
    state->ghost_expand_btn = gtk_button_new();

    GtkWidget *ghost_buttons[] = {
        state->ghost_prev_btn,
        state->ghost_play_btn,
        state->ghost_next_btn,
        state->ghost_expand_btn
    };

    const gchar *ghost_customs[] = {
        state->layout->icon_previous,
        state->is_playing ? state->layout->icon_pause : state->layout->icon_play,
        state->layout->icon_next,
        NULL
    };

    const gchar *ghost_icons[] = {
        "previous.svg", "play.svg", "next.svg",
        layout_get_expand_icon(state->layout, FALSE)
    };

    for (int i = 0; i < 4; i++) {
        gtk_widget_add_css_class(ghost_buttons[i], "control-button");
        gtk_widget_set_size_request(ghost_buttons[i], state->button_size, state->button_size);
        gtk_widget_set_can_target(ghost_buttons[i], FALSE);

        GtkWidget *icon = gtk_image_new();
        set_button_icon(icon, ghost_customs[i], ghost_icons[i], state->button_icon_size);
        gtk_button_set_child(GTK_BUTTON(ghost_buttons[i]), icon);

        gtk_box_append(GTK_BOX(ghost_box), ghost_buttons[i]);
    }

    gtk_widget_set_visible(ghost_box, FALSE);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), ghost_box);
}

static void activate(GtkApplication *app, gpointer user_data) {
    (void)user_data;
    AppState *state = g_new0(AppState, 1);
    state->app = app;
    state->is_visible = TRUE;
    state->dbus_cancellable = g_cancellable_new();
    state->layout = layout_load_config();
    GdkMonitor *target_monitor = layout_find_monitor(state->layout->monitor_name);
    layout_compute_effective_scale(state->layout, target_monitor);

    gdouble ui_s = state->layout->ui_scale;
    state->album_size       = (gint)round(120.0 * state->layout->effective_scale);
    state->button_size      = (gint)round(44.0 * ui_s);
    state->button_icon_size = (gint)round((gdouble)state->layout->icon_size * ui_s);
    if (state->album_size < 60) state->album_size = 60;
    apply_scale_css(ui_s, state->layout->effective_scale, state->layout->glass_opacity);

    if (state->layout->notifications_enabled) {
        state->notification = notification_init(app, ui_s, target_monitor);
    }

    GtkWidget *window = gtk_application_window_new(app);
    state->window = window;
    gtk_window_set_title(GTK_WINDOW(window), "HyprWave");

    if (state->layout->is_vertical) {
        gtk_window_set_default_size(GTK_WINDOW(window), (gint)round(70.0 * ui_s), -1);
    } else {
        gtk_window_set_default_size(GTK_WINDOW(window), -1, (gint)round(60.0 * ui_s));
    }
    gtk_window_set_resizable(GTK_WINDOW(window), FALSE);

    // Layer shell setup
    gtk_layer_init_for_window(GTK_WINDOW(window));
    gtk_layer_set_layer(GTK_WINDOW(window), state->layout->layer);
    gtk_layer_set_namespace(GTK_WINDOW(window), "hyprwave");
    if (state->layout->monitor_name && target_monitor) {
        gtk_layer_set_monitor(GTK_WINDOW(window), target_monitor);
    }
    if (target_monitor) {
        g_object_unref(target_monitor);
        target_monitor = NULL;
    }
    layout_setup_window_anchors(GTK_WINDOW(window), state->layout);
    gtk_layer_set_keyboard_mode(GTK_WINDOW(window), GTK_LAYER_SHELL_KEYBOARD_MODE_NONE);
    gtk_layer_set_exclusive_zone(GTK_WINDOW(window), state->layout->exclusive_zone);
    gtk_widget_set_name(window, "hyprwave-window");
    gtk_widget_add_css_class(window, "hyprwave-window");
    apply_liquid_glass(state);

    // Album cover setup
    GtkWidget *album_cover = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    state->album_cover = album_cover;
    gtk_widget_add_css_class(album_cover, "album-cover");
    gtk_widget_set_size_request(album_cover, state->album_size, state->album_size);
    gtk_widget_set_halign(album_cover, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(album_cover, GTK_ALIGN_CENTER);
    gtk_widget_set_hexpand(album_cover, FALSE);
    gtk_widget_set_vexpand(album_cover, FALSE);
    gtk_widget_set_overflow(album_cover, GTK_OVERFLOW_HIDDEN);

    GtkGesture *double_click = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(double_click), GDK_BUTTON_PRIMARY);
    gtk_widget_add_controller(album_cover, GTK_EVENT_CONTROLLER(double_click));
    g_signal_connect(double_click, "pressed", G_CALLBACK(on_album_double_click), state);

    GtkWidget *source_label = gtk_label_new("No Source");
    state->source_label = source_label;
    gtk_widget_add_css_class(source_label, "source-label");

    GtkWidget *track_title = gtk_label_new("No Track Playing");
    state->track_title = track_title;
    gtk_widget_add_css_class(track_title, "track-title");
    gtk_label_set_ellipsize(GTK_LABEL(track_title), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(track_title), 20);

    GtkWidget *artist_label = gtk_label_new("Unknown Artist");
    state->artist_label = artist_label;
    gtk_widget_add_css_class(artist_label, "artist-label");
    gtk_label_set_ellipsize(GTK_LABEL(artist_label), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(artist_label), 20);

    GtkWidget *progress_bar = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0.0, 1.0, 0.001);
    state->progress_bar = progress_bar;
    gtk_widget_add_css_class(progress_bar, "track-progress");
    gtk_scale_set_draw_value(GTK_SCALE(progress_bar), FALSE);
    gtk_widget_set_size_request(progress_bar,
                                (gint)round(140.0 * state->layout->effective_scale),
                                (gint)round(16.0 * state->layout->effective_scale));
    g_signal_connect(progress_bar, "change-value", G_CALLBACK(on_change_value), state);

    GtkEventController *controller = gtk_event_controller_legacy_new();
    g_signal_connect(controller, "event", G_CALLBACK(on_button_release_event), state);
    gtk_widget_add_controller(progress_bar, controller);

    GtkWidget *time_remaining = gtk_label_new("--:--");
    state->time_remaining = time_remaining;
    gtk_widget_add_css_class(time_remaining, "time-remaining");

    ExpandedWidgets expanded_widgets = {
        .album_cover = album_cover, .source_label = source_label,
        .track_title = track_title, .artist_label = artist_label,
        .progress_bar = progress_bar, .time_remaining = time_remaining
    };
    GtkWidget *expanded_section = layout_create_expanded_section(state->layout, &expanded_widgets);
    state->expanded_section = expanded_section;

    state->volume = volume_init(NULL, state->layout->is_vertical, state->layout->effective_scale);

    GtkWidget *expanded_with_volume;
    if (state->layout->is_vertical) {
        expanded_with_volume = gtk_box_new(GTK_ORIENTATION_VERTICAL, (gint)round(6.0 * state->layout->effective_scale));
        gtk_box_append(GTK_BOX(expanded_with_volume), state->volume->revealer);
        gtk_box_append(GTK_BOX(expanded_with_volume), expanded_section);
        gtk_widget_set_vexpand(expanded_section, TRUE);
        gtk_widget_set_vexpand(state->volume->revealer, FALSE);
    } else {
        expanded_with_volume = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, (gint)round(8.0 * state->layout->effective_scale));
        gtk_box_append(GTK_BOX(expanded_with_volume), expanded_section);
        gtk_box_append(GTK_BOX(expanded_with_volume), state->volume->revealer);
    }

    state->expanded_with_volume = expanded_with_volume;
    g_signal_connect(state->volume->revealer, "notify::child-revealed",
                     G_CALLBACK(on_volume_visibility_changed), state);

    GtkWidget *revealer = gtk_revealer_new();
    state->revealer = revealer;
    gtk_revealer_set_transition_type(GTK_REVEALER(revealer), layout_get_transition_type(state->layout));
    gtk_revealer_set_transition_duration(GTK_REVEALER(revealer), 300);
    gtk_revealer_set_child(GTK_REVEALER(revealer), expanded_with_volume);
    gtk_revealer_set_reveal_child(GTK_REVEALER(revealer), FALSE);
    g_signal_connect(revealer, "notify::child-revealed", G_CALLBACK(on_revealer_transition_done), state);

    // Control buttons
    GtkWidget *prev_btn = gtk_button_new();
    gtk_widget_set_size_request(prev_btn, state->button_size, state->button_size);
    GtkWidget *prev_icon = gtk_image_new();
    state->prev_icon = prev_icon;
    set_button_icon(prev_icon, state->layout->icon_previous, "previous.svg", state->button_icon_size);
    gtk_button_set_child(GTK_BUTTON(prev_btn), prev_icon);
    gtk_widget_add_css_class(prev_btn, "control-button");
    gtk_widget_add_css_class(prev_btn, "prev-button");
    g_signal_connect(prev_btn, "clicked", G_CALLBACK(on_prev_clicked), state);

    GtkWidget *play_btn = gtk_button_new();
    gtk_widget_set_size_request(play_btn, state->button_size, state->button_size);
    GtkWidget *play_icon = gtk_image_new();
    state->play_icon = play_icon;
    set_button_icon(play_icon, state->layout->icon_play, "play.svg", state->button_icon_size);
    gtk_button_set_child(GTK_BUTTON(play_btn), play_icon);
    gtk_widget_add_css_class(play_btn, "control-button");
    gtk_widget_add_css_class(play_btn, "play-button");
    g_signal_connect(play_btn, "clicked", G_CALLBACK(on_play_clicked), state);

    GtkWidget *next_btn = gtk_button_new();
    gtk_widget_set_size_request(next_btn, state->button_size, state->button_size);
    GtkWidget *next_icon = gtk_image_new();
    state->next_icon = next_icon;
    set_button_icon(next_icon, state->layout->icon_next, "next.svg", state->button_icon_size);
    gtk_button_set_child(GTK_BUTTON(next_btn), next_icon);
    gtk_widget_add_css_class(next_btn, "control-button");
    gtk_widget_add_css_class(next_btn, "next-button");
    g_signal_connect(next_btn, "clicked", G_CALLBACK(on_next_clicked), state);

    GtkWidget *expand_btn = gtk_button_new();
    gtk_widget_set_size_request(expand_btn, state->button_size, state->button_size);
    const gchar *initial_icon_name = layout_get_expand_icon(state->layout, FALSE);
    gchar *expand_icon_path = get_icon_path(initial_icon_name);
    GtkWidget *expand_icon = gtk_image_new_from_file(expand_icon_path);
    free_path(expand_icon_path);
    state->expand_icon = expand_icon;
    gtk_image_set_pixel_size(GTK_IMAGE(expand_icon), (gint)round(20.0 * ui_s));
    gtk_button_set_child(GTK_BUTTON(expand_btn), expand_icon);
    gtk_widget_add_css_class(expand_btn, "control-button");
    gtk_widget_add_css_class(expand_btn, "expand-button");
    g_signal_connect(expand_btn, "clicked", G_CALLBACK(on_expand_clicked), state);

    state->prev_btn = prev_btn;
    state->play_btn = play_btn;
    state->next_btn = next_btn;
    state->expand_btn = expand_btn;

    // Control bar + idle display overlay
    GtkWidget *final_control_widget;
    GtkWidget *control_bar = layout_create_control_bar(
        state->layout, &prev_btn, &play_btn, &next_btn, &expand_btn);
    state->control_bar_container = control_bar;

    if (state->layout->is_vertical) {
        if (state->layout->vertical_display_enabled) {
            state->vertical_display = vertical_display_init(ui_s, state->layout->vertical_display_show_text);
        }
        if (state->vertical_display) {
            GtkWidget *overlay = gtk_overlay_new();
            gtk_overlay_set_child(GTK_OVERLAY(overlay), control_bar);
            gtk_widget_set_can_target(state->vertical_display->container, FALSE);
            gtk_overlay_add_overlay(GTK_OVERLAY(overlay), state->vertical_display->container);
            gtk_widget_set_visible(state->vertical_display->container, FALSE);
            gtk_widget_set_opacity(state->vertical_display->container, 0.0);

            create_ghost_overlay(state, overlay, GTK_ORIENTATION_VERTICAL);
            final_control_widget = overlay;
        } else {
            final_control_widget = control_bar;
        }
    } else {
        if (state->layout->visualizer_enabled) {
            state->visualizer = visualizer_init(ui_s, state->layout->visualizer_sensitivity);
        }
        if (state->visualizer) {
            GtkWidget *overlay = gtk_overlay_new();
            gtk_overlay_set_child(GTK_OVERLAY(overlay), control_bar);
            gtk_widget_set_can_target(state->visualizer->container, FALSE);
            gtk_overlay_add_overlay(GTK_OVERLAY(overlay), state->visualizer->container);
            gtk_widget_set_visible(state->visualizer->container, FALSE);
            gtk_widget_set_opacity(state->visualizer->container, 0.0);
            state->visualizer->fade_opacity = 0.0;

            create_ghost_overlay(state, overlay, GTK_ORIENTATION_HORIZONTAL);
            final_control_widget = overlay;
        } else {
            final_control_widget = control_bar;
        }
    }

    GtkWidget *main_container = layout_create_main_container(
        state->layout, final_control_widget, revealer);

    // Window revealer
    GtkWidget *window_revealer = gtk_revealer_new();
    state->window_revealer = window_revealer;

    GtkRevealerTransitionType window_transition;
    if (state->layout->edge == EDGE_RIGHT) {
        window_transition = GTK_REVEALER_TRANSITION_TYPE_SLIDE_LEFT;
    } else if (state->layout->edge == EDGE_LEFT) {
        window_transition = GTK_REVEALER_TRANSITION_TYPE_SLIDE_RIGHT;
    } else if (state->layout->edge == EDGE_TOP) {
        window_transition = GTK_REVEALER_TRANSITION_TYPE_SLIDE_DOWN;
    } else {
        window_transition = GTK_REVEALER_TRANSITION_TYPE_SLIDE_UP;
    }
    gtk_revealer_set_transition_type(GTK_REVEALER(window_revealer), window_transition);
    gtk_revealer_set_transition_duration(GTK_REVEALER(window_revealer), 300);
    gtk_revealer_set_child(GTK_REVEALER(window_revealer), main_container);
    gtk_revealer_set_reveal_child(GTK_REVEALER(window_revealer), FALSE);
    g_signal_connect(window_revealer, "notify::child-revealed",
                     G_CALLBACK(on_window_hide_complete), state);

    gtk_window_set_child(GTK_WINDOW(window), window_revealer);

    // Pre-warm revealers for smooth first animation
    gtk_widget_realize(window);
    gtk_window_present(GTK_WINDOW(window));

    while (g_main_context_pending(NULL)) {
        g_main_context_iteration(NULL, FALSE);
    }

    guint window_duration = gtk_revealer_get_transition_duration(GTK_REVEALER(window_revealer));
    guint internal_duration = gtk_revealer_get_transition_duration(GTK_REVEALER(revealer));
    gtk_revealer_set_transition_duration(GTK_REVEALER(window_revealer), 0);
    gtk_revealer_set_transition_duration(GTK_REVEALER(revealer), 0);

    if (start_hidden) {
        gtk_revealer_set_reveal_child(GTK_REVEALER(window_revealer), FALSE);
        gtk_revealer_set_transition_duration(GTK_REVEALER(window_revealer), window_duration);
        gtk_revealer_set_transition_duration(GTK_REVEALER(revealer), internal_duration);
        state->delayed_reveal_timer = g_timeout_add(100, delayed_reveal_window, state);
    } else {
        gtk_revealer_set_reveal_child(GTK_REVEALER(window_revealer), TRUE);
    }
    gtk_widget_queue_allocate(window);
    while (g_main_context_pending(NULL)) {
        g_main_context_iteration(NULL, FALSE);
    }

    gtk_revealer_set_reveal_child(GTK_REVEALER(revealer), TRUE);
    gtk_widget_queue_allocate(window);
    while (g_main_context_pending(NULL)) {
        g_main_context_iteration(NULL, FALSE);
    }

    gtk_revealer_set_reveal_child(GTK_REVEALER(revealer), FALSE);
    gtk_widget_queue_allocate(window);
    while (g_main_context_pending(NULL)) {
        g_main_context_iteration(NULL, FALSE);
    }

    state->morph_easing = EASE_IN_OUT_CUBIC;
    memset(&state->morph_anim, 0, sizeof(MorphAnimation));
    g_print("✓ Dynamic Island animation system initialized (easing: IN_OUT_CUBIC)\n");

    gtk_revealer_set_transition_duration(GTK_REVEALER(window_revealer), window_duration);
    gtk_revealer_set_transition_duration(GTK_REVEALER(revealer), internal_duration);
    trim_heap_memory();

    if ((state->layout->is_vertical && state->vertical_display) ||
        (!state->layout->is_vertical && state->visualizer)) {
        GtkEventController *motion_controller = gtk_event_controller_motion_new();
        g_signal_connect(motion_controller, "motion", G_CALLBACK(on_mouse_motion), state);
        gtk_widget_add_controller(state->control_bar_container, motion_controller);
    }

    // Safe main-loop signal handlers + self-pipe for RT media control signals
    state->sigusr1_id = g_unix_signal_add(SIGUSR1, on_sigusr1, state);
    state->sigusr2_id = g_unix_signal_add(SIGUSR2, on_sigusr2, state);
    state->sighup_id  = g_unix_signal_add(SIGHUP,  on_sighup,  state);
    state->sigterm_id = g_unix_signal_add(SIGTERM, on_sigterm, state);
    state->sigint_id  = g_unix_signal_add(SIGINT,  on_sigterm, state);
    setup_rt_signals(state);

    // D-Bus watcher for MPRIS players
    state->dbus_conn = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, NULL);
    if (state->dbus_conn) {
        state->dbus_watch_id = g_dbus_connection_signal_subscribe(
            state->dbus_conn,
            "org.freedesktop.DBus",
            "org.freedesktop.DBus",
            "NameOwnerChanged",
            "/org/freedesktop/DBus",
            NULL,
            G_DBUS_SIGNAL_FLAGS_NONE,
            on_player_name_changed,
            state,
            NULL
        );
    }

    find_active_player(state);
    state->update_timer = g_timeout_add_seconds(1, update_position_tick, state);

    if ((state->layout->is_vertical && state->vertical_display &&
         state->layout->vertical_display_enabled &&
         state->layout->vertical_display_scroll_interval > 0) ||
        (!state->layout->is_vertical && state->visualizer &&
         state->layout->visualizer_enabled &&
         state->layout->visualizer_idle_timeout > 0)) {
        reset_idle_timer(state);
    }

    g_signal_connect(app, "shutdown", G_CALLBACK(on_shutdown), state);
}

static void on_shutdown(GtkApplication *app, gpointer user_data) {
    (void)app;
    AppState *state = (AppState *)user_data;
    if (!state) return;

    g_print("🧹 Cleaning up HyprWave...\n");

    // Cancel in-flight async operations first
    if (state->dbus_cancellable) {
        g_cancellable_cancel(state->dbus_cancellable);
        g_clear_object(&state->dbus_cancellable);
    }
    if (state->art_cancellable) {
        g_cancellable_cancel(state->art_cancellable);
        g_clear_object(&state->art_cancellable);
    }

    // Stop signal watchers & close RT signal pipe
    if (state->sigusr1_id > 0) { g_source_remove(state->sigusr1_id); state->sigusr1_id = 0; }
    if (state->sigusr2_id > 0) { g_source_remove(state->sigusr2_id); state->sigusr2_id = 0; }
    if (state->sighup_id > 0)  { g_source_remove(state->sighup_id);  state->sighup_id = 0; }
    if (state->sigterm_id > 0) { g_source_remove(state->sigterm_id); state->sigterm_id = 0; }
    if (state->sigint_id > 0)  { g_source_remove(state->sigint_id);  state->sigint_id = 0; }
    if (state->rt_pipe_watch_id > 0) {
        g_source_remove(state->rt_pipe_watch_id);
        state->rt_pipe_watch_id = 0;
    }

    signal(SIGRTMIN,     SIG_DFL);
    signal(SIGRTMIN + 1, SIG_DFL);
    signal(SIGRTMIN + 2, SIG_DFL);
    signal(SIGRTMIN + 3, SIG_DFL);
    if (rt_signal_pipe[0] >= 0) { close(rt_signal_pipe[0]); rt_signal_pipe[0] = -1; }
    if (rt_signal_pipe[1] >= 0) { close(rt_signal_pipe[1]); rt_signal_pipe[1] = -1; }

    // Stop all timers
    if (state->update_timer > 0)                { g_source_remove(state->update_timer);                state->update_timer = 0; }
    if (state->idle_timer > 0)                  { g_source_remove(state->idle_timer);                  state->idle_timer = 0; }
    if (state->notification_timer > 0)          { g_source_remove(state->notification_timer);          state->notification_timer = 0; }
    if (state->reconnect_timer > 0)             { g_source_remove(state->reconnect_timer);             state->reconnect_timer = 0; }
    if (state->re_enable_transitions_timer > 0) { g_source_remove(state->re_enable_transitions_timer); state->re_enable_transitions_timer = 0; }
    if (state->clear_seeking_timer > 0)         { g_source_remove(state->clear_seeking_timer);         state->clear_seeking_timer = 0; }
    if (state->delayed_reveal_timer > 0)        { g_source_remove(state->delayed_reveal_timer);        state->delayed_reveal_timer = 0; }

    if (state->morph_tick_id > 0 && state->control_bar_container) {
        gtk_widget_remove_tick_callback(state->control_bar_container, state->morph_tick_id);
        state->morph_tick_id = 0;
    }

    // Cleanup subsystems
    if (state->visualizer)       { visualizer_cleanup(state->visualizer);             state->visualizer = NULL; }
    if (state->vertical_display) { vertical_display_cleanup(state->vertical_display); state->vertical_display = NULL; }
    if (state->volume)           { volume_cleanup(state->volume);                     state->volume = NULL; }
    if (state->notification)     { notification_cleanup(state->notification);         state->notification = NULL; }

    // Free D-Bus resources
    if (state->dbus_watch_id > 0 && state->dbus_conn) {
        g_dbus_connection_signal_unsubscribe(state->dbus_conn, state->dbus_watch_id);
        state->dbus_watch_id = 0;
    }
    g_clear_object(&state->dbus_conn);
    g_clear_object(&state->mpris_proxy);
    g_clear_object(&state->cached_art_pixbuf);

    // Free strings & config
    g_free(state->current_player);
    g_free(state->last_track_id);
    g_free(state->last_art_url);
    g_free(state->pending_title);
    g_free(state->pending_artist);
    g_free(state->pending_art_url);

    if (state->layout) {
        layout_free_config(state->layout);
        state->layout = NULL;
    }

    g_clear_object(&global_css_provider);
    g_clear_object(&global_scale_provider);
    paths_cleanup();
    g_free(state);

    g_print("✓ Cleanup complete\n");
}

int main(int argc, char **argv) {
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--start-hidden") == 0) {
            start_hidden = TRUE;
        }
    }

    // Opt-in low-memory mode: use GTK4 Cairo renderer (avoids Vulkan/GL driver RAM)
    if (layout_load_low_memory_only()) {
        g_setenv("GSK_RENDERER", "cairo", FALSE);
        g_setenv("GDK_DISABLE", "vulkan,gl", FALSE);
    }

    GtkApplication *app = gtk_application_new("com.hyprwave.app", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);
    g_signal_connect(app, "startup",  G_CALLBACK(on_startup), NULL);

    int status = g_application_run(G_APPLICATION(app), 0, NULL);
    g_object_unref(app);
    return status;
}
