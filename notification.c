#include "notification.h"
#include "art.h"
#include <string.h>
#include <math.h>

static gboolean auto_hide_notification(gpointer user_data) {
    NotificationState *state = (NotificationState *)user_data;
    state->hide_timer = 0;
    notification_hide(state);
    return G_SOURCE_REMOVE;
}

static void on_notification_reveal_done(GObject *revealer, GParamSpec *pspec, gpointer user_data) {
    (void)pspec;
    NotificationState *state = (NotificationState *)user_data;
    if (!state || !state->window) return;

    if (!gtk_revealer_get_child_revealed(GTK_REVEALER(revealer)) && !state->is_showing) {
        // Hide surface once slide-out finishes — never crosses onto adjacent monitors!
        gtk_widget_set_visible(state->window, FALSE);
    }
}

static gboolean reveal_notification_after_present(gpointer user_data) {
    NotificationState *state = (NotificationState *)user_data;
    state->delay_timer = 0;

    if (!state->is_showing || !state->revealer) {
        return G_SOURCE_REMOVE;
    }

    gtk_revealer_set_reveal_child(GTK_REVEALER(state->revealer), TRUE);

    if (state->hide_timer > 0) {
        g_source_remove(state->hide_timer);
    }
    state->hide_timer = g_timeout_add_seconds(4, auto_hide_notification, state);

    return G_SOURCE_REMOVE;
}

NotificationState* notification_init(GtkApplication *app, gdouble ui_scale, GdkMonitor *monitor) {
    NotificationState *state = g_new0(NotificationState, 1);
    gdouble s = (ui_scale >= 1.0) ? ui_scale : 1.0;
    state->album_size = (gint)round(70.0 * s);

    GtkWidget *window = gtk_application_window_new(app);
    state->window = window;
    gtk_window_set_title(GTK_WINDOW(window), "HyprWave Notification");
    gtk_window_set_decorated(GTK_WINDOW(window), FALSE);
    gtk_window_set_resizable(GTK_WINDOW(window), FALSE);

    // Layer Shell Setup - Top Right Corner with FIXED positive margin (multi-monitor safe!)
    gtk_layer_init_for_window(GTK_WINDOW(window));
    gtk_layer_set_layer(GTK_WINDOW(window), GTK_LAYER_SHELL_LAYER_OVERLAY);
    gtk_layer_set_namespace(GTK_WINDOW(window), "hyprwave-notification");
    if (monitor) {
        gtk_layer_set_monitor(GTK_WINDOW(window), monitor);
    }

    gtk_layer_set_anchor(GTK_WINDOW(window), GTK_LAYER_SHELL_EDGE_TOP, TRUE);
    gtk_layer_set_anchor(GTK_WINDOW(window), GTK_LAYER_SHELL_EDGE_RIGHT, TRUE);
    gtk_layer_set_margin(GTK_WINDOW(window), GTK_LAYER_SHELL_EDGE_TOP, 10);
    gtk_layer_set_margin(GTK_WINDOW(window), GTK_LAYER_SHELL_EDGE_RIGHT, 10);

    gtk_layer_set_keyboard_mode(GTK_WINDOW(window), GTK_LAYER_SHELL_KEYBOARD_MODE_NONE);
    gtk_widget_add_css_class(window, "notification-window");

    GtkWidget *main_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, (gint)round(8.0 * s));
    gtk_widget_add_css_class(main_box, "notification-container");
    gtk_widget_set_overflow(main_box, GTK_OVERFLOW_HIDDEN);

    GtkWidget *header = gtk_label_new("Now Playing");
    state->header_label = header;
    gtk_widget_add_css_class(header, "notification-header");
    gtk_box_append(GTK_BOX(main_box), header);

    GtkWidget *content_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, (gint)round(12.0 * s));
    gtk_widget_add_css_class(content_box, "notification-content");

    GtkWidget *album_cover = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    state->album_cover = album_cover;
    gtk_widget_add_css_class(album_cover, "notification-album");
    gtk_widget_set_size_request(album_cover, state->album_size, state->album_size);
    gtk_widget_set_overflow(album_cover, GTK_OVERFLOW_HIDDEN);

    GtkWidget *info_panel = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_valign(info_panel, GTK_ALIGN_CENTER);

    GtkWidget *song_label = gtk_label_new("");
    state->song_label = song_label;
    gtk_widget_add_css_class(song_label, "notification-song");
    gtk_label_set_ellipsize(GTK_LABEL(song_label), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(song_label), 30);
    gtk_label_set_xalign(GTK_LABEL(song_label), 0.0);

    GtkWidget *artist_label = gtk_label_new("");
    state->artist_label = artist_label;
    gtk_widget_add_css_class(artist_label, "notification-artist");
    gtk_label_set_ellipsize(GTK_LABEL(artist_label), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(artist_label), 30);
    gtk_label_set_xalign(GTK_LABEL(artist_label), 0.0);

    gtk_box_append(GTK_BOX(info_panel), song_label);
    gtk_box_append(GTK_BOX(info_panel), artist_label);

    gtk_box_append(GTK_BOX(content_box), album_cover);
    gtk_box_append(GTK_BOX(content_box), info_panel);

    gtk_box_append(GTK_BOX(main_box), content_box);

    // Wrap in GtkRevealer (SLIDE_LEFT) so it slides smoothly in/out within its own monitor
    GtkWidget *revealer = gtk_revealer_new();
    state->revealer = revealer;
    gtk_revealer_set_transition_type(GTK_REVEALER(revealer), GTK_REVEALER_TRANSITION_TYPE_SLIDE_LEFT);
    gtk_revealer_set_transition_duration(GTK_REVEALER(revealer), 300);
    gtk_revealer_set_child(GTK_REVEALER(revealer), main_box);
    gtk_revealer_set_reveal_child(GTK_REVEALER(revealer), FALSE);
    g_signal_connect(revealer, "notify::child-revealed",
                     G_CALLBACK(on_notification_reveal_done), state);

    gtk_window_set_child(GTK_WINDOW(window), revealer);
    gtk_widget_set_visible(window, FALSE);

    state->is_showing = FALSE;
    state->hide_timer = 0;
    state->delay_timer = 0;

    return state;
}

void notification_show(NotificationState *state,
                       const gchar *title,
                       const gchar *artist,
                       const gchar *art_url,
                       const gchar *notification_type) {
    if (!state) return;

    if (state->delay_timer > 0) {
        g_source_remove(state->delay_timer);
        state->delay_timer = 0;
    }
    if (state->hide_timer > 0) {
        g_source_remove(state->hide_timer);
        state->hide_timer = 0;
    }

    if (notification_type && notification_type[0] != '\0' && state->header_label) {
        gtk_label_set_text(GTK_LABEL(state->header_label), notification_type);
    }

    const gchar *display_title = (title && title[0] != '\0') ? title : "Unknown Track";
    const gchar *display_artist = (artist && artist[0] != '\0') ? artist : "Unknown Artist";

    gtk_label_set_text(GTK_LABEL(state->song_label), display_title);

    gchar *artist_text = g_strdup_printf("By %s", display_artist);
    gtk_label_set_text(GTK_LABEL(state->artist_label), artist_text);
    g_free(artist_text);

    // Fallback load for local/data art if container is still empty
    GtkWidget *existing_art = gtk_widget_get_first_child(state->album_cover);
    if (!existing_art && art_url &&
        (g_str_has_prefix(art_url, "file://") ||
         g_str_has_prefix(art_url, "data:") ||
         art_url[0] == '/')) {
        load_album_art_to_container(art_url, state->album_cover, state->album_size);
    }

    if (state->is_showing && gtk_widget_get_visible(state->window)) {
        gtk_revealer_set_reveal_child(GTK_REVEALER(state->revealer), TRUE);
        state->hide_timer = g_timeout_add_seconds(4, auto_hide_notification, state);
    } else {
        state->is_showing = TRUE;
        gtk_revealer_set_reveal_child(GTK_REVEALER(state->revealer), FALSE);
        gtk_window_present(GTK_WINDOW(state->window));
        state->delay_timer = g_timeout_add(30, reveal_notification_after_present, state);
    }
}

void notification_hide(NotificationState *state) {
    if (!state) return;

    if (state->delay_timer > 0) {
        g_source_remove(state->delay_timer);
        state->delay_timer = 0;
    }

    if (!state->is_showing) return;

    state->is_showing = FALSE;

    if (state->hide_timer > 0) {
        g_source_remove(state->hide_timer);
        state->hide_timer = 0;
    }

    gtk_revealer_set_reveal_child(GTK_REVEALER(state->revealer), FALSE);
}

void notification_cleanup(NotificationState *state) {
    if (!state) return;

    if (state->delay_timer > 0) {
        g_source_remove(state->delay_timer);
        state->delay_timer = 0;
    }
    if (state->hide_timer > 0) {
        g_source_remove(state->hide_timer);
        state->hide_timer = 0;
    }

    if (state->window) {
        gtk_window_destroy(GTK_WINDOW(state->window));
        state->window = NULL;
    }

    g_free(state);
}
