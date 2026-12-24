#ifndef NOTIFICATION_H
#define NOTIFICATION_H

#include <gtk/gtk.h>
#include <gtk4-layer-shell.h>

typedef struct {
    GtkWidget *window;
    GtkWidget *revealer;
    GtkWidget *header_label;
    GtkWidget *album_cover;
    GtkWidget *song_label;
    GtkWidget *artist_label;
    guint hide_timer;
    guint delay_timer;
    gint album_size;
    gboolean is_showing;
} NotificationState;

// Initialize notification system (optionally pinned to a specific monitor)
NotificationState* notification_init(GtkApplication *app, gdouble ui_scale, GdkMonitor *monitor);

// Show notification with track info
void notification_show(NotificationState *state,
                       const gchar *title,
                       const gchar *artist,
                       const gchar *art_url,
                       const gchar *notification_type);

// Hide notification
void notification_hide(NotificationState *state);

// Cleanup
void notification_cleanup(NotificationState *state);

#endif // NOTIFICATION_H
