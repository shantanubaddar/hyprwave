#ifndef ART_H
#define ART_H

#include <gtk/gtk.h>
#include <gio/gio.h>
#include <gdk-pixbuf/gdk-pixbuf.h>

typedef void (*ArtLoadedCallback)(GdkPixbuf *pixbuf, gpointer user_data);

// Load album art synchronously into a container (local files or fallback)
GtkWidget* load_album_art_to_container(const gchar *art_url, GtkWidget *container, gint size);

// Set an already-decoded GdkPixbuf into a container (scales if needed)
GtkWidget* set_album_art_pixbuf(GdkPixbuf *pixbuf, GtkWidget *container, gint size);

// Fetch album art (sync for fast local file://, async non-blocking for http(s)://)
// Callback receives a GdkPixbuf* (or NULL on failure/cancel) owned by caller during callback;
// callback should ref it if keeping it beyond the call.
void fetch_album_art_async(const gchar *art_url,
                           gint size,
                           GCancellable *cancellable,
                           ArtLoadedCallback callback,
                           gpointer user_data);

// Clear existing album art from container
void clear_album_art_container(GtkWidget *container);

#endif // ART_H
