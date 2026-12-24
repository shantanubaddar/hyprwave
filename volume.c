#include "volume.h"
#include "paths.h"
#include <math.h>

static void set_symbolic_volume_icon(VolumeState *state, const gchar *icon_name) {
    if (!state || !state->icon || !icon_name) return;

    gchar *icon_path = get_icon_path(icon_name);
    gint icon_px = (gint)round(18.0 * state->scale);
    if (icon_px < 16) icon_px = 16;

    GFile *file = g_file_new_for_path(icon_path);
    GtkIconPaintable *paintable = gtk_icon_paintable_new_for_file(file, icon_px, 1);
    if (paintable) {
        gtk_image_set_from_paintable(GTK_IMAGE(state->icon), GDK_PAINTABLE(paintable));
        g_object_unref(paintable);
    } else {
        gtk_image_set_from_file(GTK_IMAGE(state->icon), icon_path);
    }
    gtk_image_set_pixel_size(GTK_IMAGE(state->icon), icon_px);
    g_object_unref(file);
    free_path(icon_path);
}

static gboolean auto_hide_volume(gpointer user_data) {
    VolumeState *state = (VolumeState *)user_data;
    state->hide_timer = 0;
    volume_hide(state);
    return G_SOURCE_REMOVE;
}

static void reset_hide_timer(VolumeState *state) {
    if (state->hide_timer > 0) {
        g_source_remove(state->hide_timer);
    }
    state->hide_timer = g_timeout_add_seconds(3, auto_hide_volume, state);
}

void volume_update_icon(VolumeState *state, gint percentage) {
    if (!state || !state->icon) return;

    const gchar *icon_name;
    if (percentage == 0) {
        icon_name = "volume-mute-symbolic.svg";
    } else if (percentage <= 25) {
        icon_name = "volume-low-symbolic.svg";
    } else if (percentage <= 50) {
        icon_name = "volume-medium-symbolic.svg";
    } else {
        icon_name = "volume-high-symbolic.svg";
    }

    if (state->current_icon_name && g_strcmp0(state->current_icon_name, icon_name) == 0) {
        return;
    }

    state->current_icon_name = icon_name;
    set_symbolic_volume_icon(state, icon_name);
}

void volume_apply_scale(VolumeState *state, gdouble scale) {
    if (!state) return;
    if (scale < 1.0) scale = 1.0;
    state->scale = scale;

    gtk_box_set_spacing(GTK_BOX(state->container), (gint)round(6.0 * scale));

    if (state->is_vertical) {
        gtk_widget_set_size_request(state->slider,
                                    (gint)round(80.0 * scale),
                                    (gint)round(20.0 * scale));
    } else {
        gtk_widget_set_size_request(state->slider,
                                    (gint)round(20.0 * scale),
                                    (gint)round(68.0 * scale));
    }

    if (state->current_icon_name) {
        set_symbolic_volume_icon(state, state->current_icon_name);
    }
}

void volume_set_proxy(VolumeState *state, GDBusProxy *proxy) {
    if (!state) return;
    if (state->mpris_proxy == proxy) return;

    g_clear_object(&state->mpris_proxy);
    if (proxy) {
        state->mpris_proxy = g_object_ref(proxy);
    }
}

static gboolean delayed_volume_set(gpointer user_data) {
    VolumeState *state = (VolumeState *)user_data;
    state->pending_set_timer = 0;

    if (!state->mpris_proxy) {
        return G_SOURCE_REMOVE;
    }

    g_dbus_proxy_call(
        state->mpris_proxy,
        "org.freedesktop.DBus.Properties.Set",
        g_variant_new("(ssv)",
            "org.mpris.MediaPlayer2.Player",
            "Volume",
            g_variant_new_double(state->pending_volume)),
        G_DBUS_CALL_FLAGS_NONE,
        -1,
        NULL,
        NULL,
        NULL
    );

    return G_SOURCE_REMOVE;
}

static void on_volume_changed(GtkRange *range, gpointer user_data) {
    VolumeState *state = (VolumeState *)user_data;
    gdouble value = gtk_range_get_value(range);

    state->pending_volume = value;

    if (state->pending_set_timer > 0) {
        g_source_remove(state->pending_set_timer);
    }

    state->pending_set_timer = g_timeout_add(100, delayed_volume_set, state);

    gint percentage = (gint)round(value * 100);
    volume_update_icon(state, percentage);

    gchar *text = g_strdup_printf("%d%%", percentage);
    gtk_label_set_text(GTK_LABEL(state->percentage), text);
    g_free(text);

    reset_hide_timer(state);
}

VolumeState* volume_init(GDBusProxy *mpris_proxy, gboolean is_vertical, gdouble scale) {
    VolumeState *state = g_new0(VolumeState, 1);
    state->mpris_proxy = mpris_proxy ? g_object_ref(mpris_proxy) : NULL;
    state->is_vertical = is_vertical;
    state->scale = (scale >= 1.0) ? scale : 1.0;
    state->is_showing = FALSE;
    state->hide_timer = 0;
    state->pending_set_timer = 0;
    state->pending_volume = 0.5;
    state->current_icon_name = NULL;

    state->current_volume = volume_get_current(state);

    GtkOrientation orientation = is_vertical ? GTK_ORIENTATION_HORIZONTAL : GTK_ORIENTATION_VERTICAL;
    GtkWidget *container = gtk_box_new(orientation, (gint)round(6.0 * state->scale));
    state->container = container;
    gtk_widget_add_css_class(container, "volume-container");

    // Align flush with the expanded card (height in horizontal layout, width in vertical layout)
    if (is_vertical) {
        gtk_widget_set_halign(container, GTK_ALIGN_FILL);
        gtk_widget_set_valign(container, GTK_ALIGN_CENTER);
        gtk_widget_set_hexpand(container, TRUE);
    } else {
        gtk_widget_set_halign(container, GTK_ALIGN_CENTER);
        gtk_widget_set_valign(container, GTK_ALIGN_FILL);
        gtk_widget_set_vexpand(container, TRUE);
    }

    // Symbolic speaker icon (automatically matches theme --text-primary)
    gint initial_percentage = (gint)round(state->current_volume * 100);
    GtkWidget *icon = gtk_image_new();
    state->icon = icon;
    gtk_widget_add_css_class(icon, "volume-icon");
    volume_update_icon(state, initial_percentage);

    // Volume slider
    GtkWidget *slider = gtk_scale_new_with_range(
        is_vertical ? GTK_ORIENTATION_HORIZONTAL : GTK_ORIENTATION_VERTICAL,
        0.0, 1.0, 0.01
    );
    state->slider = slider;
    gtk_widget_add_css_class(slider, "volume-slider");
    gtk_scale_set_draw_value(GTK_SCALE(slider), FALSE);
    gtk_range_set_value(GTK_RANGE(slider), state->current_volume);

    if (is_vertical) {
        gtk_widget_set_hexpand(slider, TRUE);
        gtk_widget_set_size_request(slider,
                                    (gint)round(80.0 * state->scale),
                                    (gint)round(20.0 * state->scale));
    } else {
        gtk_widget_set_vexpand(slider, TRUE);
        gtk_widget_set_size_request(slider,
                                    (gint)round(20.0 * state->scale),
                                    (gint)round(68.0 * state->scale));
        gtk_range_set_inverted(GTK_RANGE(slider), TRUE);
    }

    g_signal_connect(slider, "value-changed", G_CALLBACK(on_volume_changed), state);

    gchar *percentage_text = g_strdup_printf("%d%%", initial_percentage);
    GtkWidget *percentage = gtk_label_new(percentage_text);
    g_free(percentage_text);
    state->percentage = percentage;
    gtk_widget_add_css_class(percentage, "volume-percentage");

    gtk_box_append(GTK_BOX(container), icon);
    gtk_box_append(GTK_BOX(container), slider);
    gtk_box_append(GTK_BOX(container), percentage);

    GtkWidget *revealer = gtk_revealer_new();
    state->revealer = revealer;
    gtk_revealer_set_transition_type(GTK_REVEALER(revealer),
        is_vertical ? GTK_REVEALER_TRANSITION_TYPE_SLIDE_UP :
                      GTK_REVEALER_TRANSITION_TYPE_SLIDE_LEFT);
    gtk_revealer_set_transition_duration(GTK_REVEALER(revealer), 250);
    gtk_revealer_set_child(GTK_REVEALER(revealer), container);
    gtk_revealer_set_reveal_child(GTK_REVEALER(revealer), FALSE);

    if (is_vertical) {
        gtk_widget_set_halign(revealer, GTK_ALIGN_FILL);
        gtk_widget_set_hexpand(revealer, TRUE);
    } else {
        gtk_widget_set_valign(revealer, GTK_ALIGN_FILL);
        gtk_widget_set_vexpand(revealer, TRUE);
    }

    return state;
}

void volume_show(VolumeState *state) {
    if (!state || state->is_showing) return;

    state->current_volume = volume_get_current(state);

    g_signal_handlers_block_by_func(state->slider, on_volume_changed, state);
    gtk_range_set_value(GTK_RANGE(state->slider), state->current_volume);
    g_signal_handlers_unblock_by_func(state->slider, on_volume_changed, state);

    gint percentage = (gint)round(state->current_volume * 100);
    volume_update_icon(state, percentage);

    gchar *text = g_strdup_printf("%d%%", percentage);
    gtk_label_set_text(GTK_LABEL(state->percentage), text);
    g_free(text);

    state->is_showing = TRUE;
    gtk_revealer_set_reveal_child(GTK_REVEALER(state->revealer), TRUE);

    reset_hide_timer(state);
}

void volume_hide(VolumeState *state) {
    if (!state || !state->is_showing) return;

    state->is_showing = FALSE;

    if (state->hide_timer > 0) {
        g_source_remove(state->hide_timer);
        state->hide_timer = 0;
    }

    if (state->pending_set_timer > 0) {
        g_source_remove(state->pending_set_timer);
        state->pending_set_timer = 0;
    }

    gtk_revealer_set_reveal_child(GTK_REVEALER(state->revealer), FALSE);
}

void volume_set(VolumeState *state, gdouble volume) {
    if (!state || !state->mpris_proxy) return;

    if (volume < 0.0) volume = 0.0;
    if (volume > 1.0) volume = 1.0;

    state->current_volume = volume;
    state->pending_volume = volume;

    g_dbus_proxy_call(
        state->mpris_proxy,
        "org.freedesktop.DBus.Properties.Set",
        g_variant_new("(ssv)",
            "org.mpris.MediaPlayer2.Player",
            "Volume",
            g_variant_new_double(volume)),
        G_DBUS_CALL_FLAGS_NONE,
        -1,
        NULL,
        NULL,
        NULL
    );
}

gdouble volume_get_current(VolumeState *state) {
    if (!state || !state->mpris_proxy) return 0.5;

    GVariant *volume_var = g_dbus_proxy_get_cached_property(
        state->mpris_proxy, "Volume");

    if (volume_var) {
        gdouble volume = g_variant_get_double(volume_var);
        g_variant_unref(volume_var);
        if (volume < 0.0) volume = 0.0;
        if (volume > 1.0) volume = 1.0;
        return volume;
    }

    return 0.5;
}

void volume_cleanup(VolumeState *state) {
    if (!state) return;

    if (state->hide_timer > 0) {
        g_source_remove(state->hide_timer);
        state->hide_timer = 0;
    }

    if (state->pending_set_timer > 0) {
        g_source_remove(state->pending_set_timer);
        state->pending_set_timer = 0;
    }

    g_clear_object(&state->mpris_proxy);
    g_free(state);
}
