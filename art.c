#include "art.h"
#include <string.h>

// Suppress deprecated warnings for gtk_picture_new_for_pixbuf (still functional in GTK4)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"

void clear_album_art_container(GtkWidget *container) {
    if (!container) return;
    GtkWidget *child = gtk_widget_get_first_child(container);
    while (child) {
        GtkWidget *next = gtk_widget_get_next_sibling(child);
        gtk_widget_unparent(child);
        child = next;
    }
}

// Decode inline data:image/...;base64,... URIs (used by Orchard, Electron, Tauri, web players)
static GdkPixbuf* load_pixbuf_from_data_uri(const gchar *uri, gint size) {
    const gchar *comma = strchr(uri, ',');
    if (!comma) return NULL;

    // Only base64 data URIs are expected for binary image formats
    const gchar *b64_marker = g_strstr_len(uri, comma - uri, ";base64");
    if (!b64_marker) return NULL;

    gsize decoded_len = 0;
    guchar *raw = g_base64_decode(comma + 1, &decoded_len);
    if (!raw || decoded_len == 0) {
        g_free(raw);
        return NULL;
    }

    GInputStream *mem_stream = g_memory_input_stream_new_from_data(raw, (gssize)decoded_len, g_free);
    GError *error = NULL;
    GdkPixbuf *pixbuf = gdk_pixbuf_new_from_stream_at_scale(
        mem_stream, size, size, FALSE, NULL, &error);
    if (error) {
        g_error_free(error);
        g_clear_object(&pixbuf);
    }
    g_object_unref(mem_stream);
    return pixbuf;
}

static GdkPixbuf* load_pixbuf_from_local_path(const gchar *path, gint size) {
    if (!path || !g_file_test(path, G_FILE_TEST_EXISTS)) return NULL;

    GError *error = NULL;
    GdkPixbuf *pixbuf = gdk_pixbuf_new_from_file_at_scale(path, size, size, FALSE, &error);
    if (error) {
        g_error_free(error);
        g_clear_object(&pixbuf);
    }
    return pixbuf;
}

GtkWidget* set_album_art_pixbuf(GdkPixbuf *pixbuf, GtkWidget *container, gint size) {
    if (!pixbuf || !container || size <= 0) return NULL;

    GdkPixbuf *scaled = NULL;
    GdkPixbuf *to_use = pixbuf;

    if (gdk_pixbuf_get_width(pixbuf) != size || gdk_pixbuf_get_height(pixbuf) != size) {
        scaled = gdk_pixbuf_scale_simple(pixbuf, size, size, GDK_INTERP_BILINEAR);
        if (scaled) {
            to_use = scaled;
        }
    }

    GtkWidget *image = gtk_picture_new_for_pixbuf(to_use);
    gtk_widget_set_size_request(image, size, size);

    if (size > 100) {
        gtk_picture_set_can_shrink(GTK_PICTURE(image), TRUE);
        gtk_picture_set_content_fit(GTK_PICTURE(image), GTK_CONTENT_FIT_CONTAIN);
        gtk_widget_set_halign(image, GTK_ALIGN_CENTER);
        gtk_widget_set_valign(image, GTK_ALIGN_CENTER);
        gtk_widget_set_hexpand(image, FALSE);
        gtk_widget_set_vexpand(image, FALSE);
    } else {
        gtk_picture_set_content_fit(GTK_PICTURE(image), GTK_CONTENT_FIT_COVER);
    }

    clear_album_art_container(container);
    gtk_box_append(GTK_BOX(container), image);

    if (scaled) {
        g_object_unref(scaled);
    }

    return image;
}

GtkWidget* load_album_art_to_container(const gchar *art_url, GtkWidget *container, gint size) {
    if (!art_url || art_url[0] == '\0' || !container) return NULL;

    GdkPixbuf *pixbuf = NULL;

    if (g_str_has_prefix(art_url, "file://")) {
        gchar *file_path = g_filename_from_uri(art_url, NULL, NULL);
        pixbuf = load_pixbuf_from_local_path(file_path, size);
        g_free(file_path);
    } else if (art_url[0] == '/') {
        pixbuf = load_pixbuf_from_local_path(art_url, size);
    } else if (g_str_has_prefix(art_url, "data:")) {
        pixbuf = load_pixbuf_from_data_uri(art_url, size);
    } else if (g_str_has_prefix(art_url, "http://") || g_str_has_prefix(art_url, "https://")) {
        GFile *file = g_file_new_for_uri(art_url);
        GError *error = NULL;
        GFileInputStream *stream = g_file_read(file, NULL, &error);
        if (stream && !error) {
            pixbuf = gdk_pixbuf_new_from_stream_at_scale(
                G_INPUT_STREAM(stream), size, size, FALSE, NULL, &error);
            if (error) {
                g_error_free(error);
                g_clear_object(&pixbuf);
            }
        } else if (error) {
            g_error_free(error);
        }
        if (stream) g_object_unref(stream);
        g_object_unref(file);
    }

    if (!pixbuf) return NULL;

    GtkWidget *image = set_album_art_pixbuf(pixbuf, container, size);
    g_object_unref(pixbuf);
    return image;
}

typedef struct {
    gint size;
    GCancellable *cancellable;
    ArtLoadedCallback callback;
    gpointer user_data;
} ArtFetchContext;

static void art_fetch_context_free(ArtFetchContext *ctx) {
    if (!ctx) return;
    g_clear_object(&ctx->cancellable);
    g_free(ctx);
}

static void on_pixbuf_loaded(GObject *source_object, GAsyncResult *res, gpointer user_data) {
    (void)source_object;
    ArtFetchContext *ctx = (ArtFetchContext *)user_data;
    GError *error = NULL;
    GdkPixbuf *pixbuf = gdk_pixbuf_new_from_stream_finish(res, &error);

    if (error) {
        gboolean cancelled = g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED);
        g_error_free(error);
        g_clear_object(&pixbuf);
        if (!cancelled && ctx->callback) {
            ctx->callback(NULL, ctx->user_data);
        }
        art_fetch_context_free(ctx);
        return;
    }

    if (ctx->callback) {
        ctx->callback(pixbuf, ctx->user_data);
    }
    g_clear_object(&pixbuf);
    art_fetch_context_free(ctx);
}

static void on_file_read_ready(GObject *source_object, GAsyncResult *res, gpointer user_data) {
    ArtFetchContext *ctx = (ArtFetchContext *)user_data;
    GError *error = NULL;
    GFileInputStream *stream = g_file_read_finish(G_FILE(source_object), res, &error);

    if (error || !stream) {
        gboolean cancelled = error && g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED);
        if (error) g_error_free(error);
        if (stream) g_object_unref(stream);
        if (!cancelled && ctx->callback) {
            ctx->callback(NULL, ctx->user_data);
        }
        art_fetch_context_free(ctx);
        return;
    }

    gdk_pixbuf_new_from_stream_at_scale_async(
        G_INPUT_STREAM(stream),
        ctx->size,
        ctx->size,
        FALSE,
        ctx->cancellable,
        on_pixbuf_loaded,
        ctx
    );
    g_object_unref(stream);
}

void fetch_album_art_async(const gchar *art_url,
                           gint size,
                           GCancellable *cancellable,
                           ArtLoadedCallback callback,
                           gpointer user_data) {
    if (!callback) return;
    if (!art_url || art_url[0] == '\0' || size <= 0) {
        callback(NULL, user_data);
        return;
    }

    // Fast path for local files (also avoids Chromium deleting ephemeral /tmp files)
    if (g_str_has_prefix(art_url, "file://")) {
        gchar *file_path = g_filename_from_uri(art_url, NULL, NULL);
        GdkPixbuf *pixbuf = load_pixbuf_from_local_path(file_path, size);
        g_free(file_path);
        callback(pixbuf, user_data);
        g_clear_object(&pixbuf);
        return;
    }

    // Bare absolute filesystem paths (some MPRIS players omit file://)
    if (art_url[0] == '/') {
        GdkPixbuf *pixbuf = load_pixbuf_from_local_path(art_url, size);
        callback(pixbuf, user_data);
        g_clear_object(&pixbuf);
        return;
    }

    // Inline data:image/...;base64,... URIs (Orchard, Electron, web players)
    if (g_str_has_prefix(art_url, "data:")) {
        GdkPixbuf *pixbuf = load_pixbuf_from_data_uri(art_url, size);
        callback(pixbuf, user_data);
        g_clear_object(&pixbuf);
        return;
    }

    // Non-blocking async fetch for HTTP/HTTPS URLs
    if (g_str_has_prefix(art_url, "http://") || g_str_has_prefix(art_url, "https://")) {
        ArtFetchContext *ctx = g_new0(ArtFetchContext, 1);
        ctx->size = size;
        ctx->cancellable = cancellable ? g_object_ref(cancellable) : NULL;
        ctx->callback = callback;
        ctx->user_data = user_data;

        GFile *file = g_file_new_for_uri(art_url);
        g_file_read_async(file, G_PRIORITY_DEFAULT, cancellable, on_file_read_ready, ctx);
        g_object_unref(file);
        return;
    }

    callback(NULL, user_data);
}

#pragma GCC diagnostic pop
