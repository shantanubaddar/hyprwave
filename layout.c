#include "layout.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>

static gint parse_card_scale_value(const gchar *val) {
    if (!val || val[0] == '\0') return 0;  // auto
    if (g_ascii_strcasecmp(val, "auto") == 0) return 0;

    char *endptr = NULL;
    long n = strtol(val, &endptr, 10);
    if (endptr == val) return 0;
    if (n < 1) return 1;
    if (n > 4) return 4;
    return (gint)n;
}

gint layout_load_card_scale_only(void) {
    gint result = 0;  // auto by default
    gchar *config_file = g_build_filename(g_get_user_config_dir(), "hyprwave", "config.conf", NULL);
    GKeyFile *keyfile = g_key_file_new();

    if (g_key_file_load_from_file(keyfile, config_file, G_KEY_FILE_NONE, NULL)) {
        gchar *scale_str = g_key_file_get_string(keyfile, "General", "card_scale", NULL);
        if (scale_str) {
            g_strstrip(scale_str);
            result = parse_card_scale_value(scale_str);
            g_free(scale_str);
        }
    }

    g_key_file_free(keyfile);
    g_free(config_file);
    return result;
}

static gboolean load_general_bool_only(const gchar *key, gboolean default_val) {
    gboolean result = default_val;
    gchar *config_file = g_build_filename(g_get_user_config_dir(), "hyprwave", "config.conf", NULL);
    GKeyFile *keyfile = g_key_file_new();

    if (g_key_file_load_from_file(keyfile, config_file, G_KEY_FILE_NONE, NULL)) {
        GError *error = NULL;
        gboolean val = g_key_file_get_boolean(keyfile, "General", key, &error);
        if (!error) {
            result = val;
        } else {
            g_clear_error(&error);
        }
    }

    g_key_file_free(keyfile);
    g_free(config_file);
    return result;
}

gboolean layout_load_liquid_glass_only(void) {
    return load_general_bool_only("liquid_glass", FALSE);
}

gdouble layout_load_glass_opacity_only(void) {
    gdouble result = 0.55;
    gchar *config_file = g_build_filename(g_get_user_config_dir(), "hyprwave", "config.conf", NULL);
    GKeyFile *keyfile = g_key_file_new();

    if (g_key_file_load_from_file(keyfile, config_file, G_KEY_FILE_NONE, NULL)) {
        GError *error = NULL;
        gdouble val = g_key_file_get_double(keyfile, "General", "glass_opacity", &error);
        if (!error) {
            if (val < 0.15) val = 0.15;
            if (val > 0.95) val = 0.95;
            result = val;
        } else {
            g_clear_error(&error);
        }
    }

    g_key_file_free(keyfile);
    g_free(config_file);
    return result;
}

gboolean layout_load_low_memory_only(void) {
    return load_general_bool_only("low_memory", FALSE);
}

static gchar* expand_user_path(const gchar *raw) {
    if (!raw) return NULL;
    gchar *trimmed = g_strstrip(g_strdup(raw));
    if (trimmed[0] == '\0') {
        g_free(trimmed);
        return NULL;
    }
    if (trimmed[0] == '~' && (trimmed[1] == '/' || trimmed[1] == '\0')) {
        gchar *expanded = g_build_filename(g_get_home_dir(), trimmed + 1, NULL);
        g_free(trimmed);
        return expanded;
    }
    return trimmed;
}

static void load_icons_from_keyfile(GKeyFile *keyfile, LayoutConfig *config) {
    if (!keyfile || !config) return;

    const gchar *keys[] = { "play", "pause", "next", "previous" };
    gchar **targets[]   = { &config->icon_play, &config->icon_pause,
                            &config->icon_next, &config->icon_previous };

    for (int i = 0; i < 4; i++) {
        g_clear_pointer(targets[i], g_free);
        gchar *val = g_key_file_get_string(keyfile, "Icons", keys[i], NULL);
        if (val) {
            *targets[i] = expand_user_path(val);
            g_free(val);
        }
    }

    GError *error = NULL;
    gint sz = g_key_file_get_integer(keyfile, "Icons", "size", &error);
    if (!error) {
        if (sz < 12) sz = 12;
        if (sz > 40) sz = 40;
        config->icon_size = sz;
    } else {
        g_clear_error(&error);
        config->icon_size = 20;
    }
}

void layout_reload_custom_icons(LayoutConfig *config) {
    if (!config) return;
    gchar *config_file = g_build_filename(g_get_user_config_dir(), "hyprwave", "config.conf", NULL);
    GKeyFile *keyfile = g_key_file_new();

    if (g_key_file_load_from_file(keyfile, config_file, G_KEY_FILE_NONE, NULL)) {
        load_icons_from_keyfile(keyfile, config);
    }

    g_key_file_free(keyfile);
    g_free(config_file);
}

GdkMonitor* layout_find_monitor(const gchar *monitor_name) {
    GdkDisplay *display = gdk_display_get_default();
    if (!display) return NULL;
    GListModel *monitors = gdk_display_get_monitors(display);
    if (!monitors) return NULL;

    guint n = g_list_model_get_n_items(monitors);
    if (n == 0) return NULL;

    if (monitor_name && monitor_name[0] != '\0') {
        for (guint i = 0; i < n; i++) {
            GdkMonitor *mon = GDK_MONITOR(g_list_model_get_item(monitors, i));
            const gchar *connector = gdk_monitor_get_connector(mon);
            if (connector && g_ascii_strcasecmp(connector, monitor_name) == 0) {
                return mon;  // Transfer full
            }
            g_object_unref(mon);
        }
        g_printerr("Warning: Configured monitor '%s' not found; using default monitor\n", monitor_name);
    }

    return GDK_MONITOR(g_list_model_get_item(monitors, 0));  // Transfer full
}

gdouble layout_compute_effective_scale(LayoutConfig *config, GdkMonitor *monitor) {
    if (!config) return 1.0;

    gint mon_w = 1366;
    gint mon_h = 768;

    if (monitor) {
        GdkRectangle geom;
        gdk_monitor_get_geometry(monitor, &geom);
        if (geom.width > 0 && geom.height > 0) {
            mon_w = geom.width;
            mon_h = geom.height;
        }
    }

    // 1. Global UI scale (control bar, buttons, visualizer, notifications)
    //    Auto-adjusts relative to 768p (Inspiron 11 3000) baseline.
    gdouble ui_scale = 1.0;
    if (config->auto_scale) {
        ui_scale = (gdouble)mon_h / 768.0;
        if (ui_scale < 1.0) ui_scale = 1.0;
        if (ui_scale > 3.0) ui_scale = 3.0;
        ui_scale = round(ui_scale * 10.0) / 10.0;
    }
    config->ui_scale = ui_scale;

    // 2. Expanded card scale = ui_scale * card_scale (1..4; 0/auto = 1x of ui_scale)
    gdouble card_mult = (config->card_scale >= 1 && config->card_scale <= 4)
                            ? (gdouble)config->card_scale
                            : 1.0;
    gdouble card_scale = ui_scale * card_mult;
    if (card_scale < 1.0) card_scale = 1.0;
    if (card_scale > 4.0) card_scale = 4.0;

    // Safety cap so an explicit 3x/4x card doesn't overflow off the monitor
    gdouble base_w = config->is_vertical ? 200.0 : 420.0;
    gdouble base_h = config->is_vertical ? 340.0 : 180.0;
    gdouble max_w_scale = (mon_w * 0.85) / base_w;
    gdouble max_h_scale = (mon_h * 0.72) / base_h;
    gdouble max_safe = fmin(max_w_scale, max_h_scale);
    if (max_safe < 1.0) max_safe = 1.0;
    if (card_scale > max_safe) {
        card_scale = floor(max_safe * 10.0) / 10.0;
        if (card_scale < 1.0) card_scale = 1.0;
    }

    config->effective_scale = card_scale;
    g_print("Monitor: %dx%d | ui_scale=%.2fx (%s) | card_scale=%s -> effective_card=%.2fx\n",
            mon_w, mon_h,
            ui_scale, config->auto_scale ? "auto" : "fixed",
            config->card_scale == 0 ? "auto" :
            config->card_scale == 1 ? "1x" :
            config->card_scale == 2 ? "2x" :
            config->card_scale == 3 ? "3x" : "4x",
            card_scale);
    return card_scale;
}

// ========================================
// CONFIG LOADING
// ========================================

LayoutConfig* layout_load_config(void) {
    LayoutConfig *config = g_new0(LayoutConfig, 1);
    
    gchar *config_dir = g_build_filename(g_get_user_config_dir(), "hyprwave", NULL);
    gchar *config_file = g_build_filename(config_dir, "config.conf", NULL);
    
    // Create config directory if it doesn't exist
    g_mkdir_with_parents(config_dir, 0755);
    
    // Check if config file exists, create default if not
    if (!g_file_test(config_file, G_FILE_TEST_EXISTS)) {
// Around line 22, add to the default config string:
gchar *default_config = 
    "# HyprWave Configuration File\n"
    "\n"
    "[General]\n"
    "# Edge to anchor HyprWave to\n"
    "# Options: right, left, top, bottom\n"
    "edge = right\n"
    "\n"
    "# Margin from the screen edge (in pixels)\n"
    "margin = 10\n"
    "\n"
    "# Layer to render on: background, bottom, top, or overlay\n"
    "layer = overlay\n"
    "\n"
    "# Exclusive zone: 0 = respect other bars (waybar), -1 = overlap everything\n"
    "exclusive_zone = 0\n"
    "\n"
    "# Auto-scale entire UI (control bar, buttons, visualizer, notifications) to screen size\n"
    "auto_scale = true\n"
    "\n"
    "# Expanded card size ratio: auto, 1, 2, 3, or 4\n"
    "card_scale = auto\n"
    "\n"
    "# Optional: pin HyprWave to a specific monitor connector (e.g. DP-1, eDP-1, HDMI-A-1)\n"
    "# Leave empty to use the default monitor\n"
    "monitor =\n"
    "\n"
    "# Enable macOS Liquid Glass translucent/specular styling (pairs with compositor blur)\n"
    "liquid_glass = false\n"
    "\n"
    "# Liquid Glass frost opacity (0.15 = very sheer, 0.55 = balanced, 0.85 = dense frost)\n"
    "glass_opacity = 0.55\n"
    "\n"
    "# Opt-in software Cairo renderer to save ~12MB RAM on low-memory systems\n"
    "low_memory = false\n"
    "\n"
    "[MusicPlayer]\n"
    "# Comma-separated list of preferred music players (first = highest priority)\n"
    "# HyprWave will search for these in order and latch onto the first one found\n"
    "# Leave empty to connect to any available player\n"
    "# Common names: spotify, vlc, firefox, chromium, mpd, rhythmbox, strawberry\n"
    "preference = spotify,vlc\n"
    "\n"
    "[Keybinds]\n"
    "# Toggle HyprWave visibility (hide/show entire window)\n"
    "toggle_visibility = Super+Shift+M\n"
    "\n"
    "# Toggle expanded section (show/hide album details)\n"
    "toggle_expand = Super+M\n"
    "\n"
    "[Notifications]\n"
    "# Enable/disable notifications\n"
    "enabled = true\n"
    "\n"
    "# Show notification when song changes\n"
    "now_playing = true\n"
    "\n"
    "[Visualizer]\n"                          // NEW SECTION
    "# Enable/disable visualizer (horizontal layout only)\n"
    "enabled = true\n"
    "\n"
    "# Idle timeout in seconds before visualizer appears\n"
    "# Set to 0 to disable auto-activation (visualizer only shows on demand)\n"
    "idle_timeout = 30\n"
    "\n"
    "# Sensitivity multiplier for visualizer bar heights (default: 1.0, range: 0.1 - 20.0)\n"
    "sensitivity = 1.0\n"
    "\n"
    "[VerticalDisplay]\n"
    "# Enable/disable vertical display (vertical layout only)\n"
    "enabled = true\n"
    "\n"
    "# Idle timeout in seconds before vertical display appears\n"
    "# Set to 0 to disable auto-activation (display only shows on demand)\n"
    "idle_timeout = 5\n"
    "\n"
    "# Show scrolling song/artist text in vertical idle mode (false = clock/status only)\n"
    "show_text = true\n"
    "\n"
    "[Icons]\n"
    "# Optional custom control button icon paths (PNG, SVG, JPG, WebP; supports ~/ paths)\n"
    "# Leave empty to use built-in icons\n"
    "play =\n"
    "pause =\n"
    "next =\n"
    "previous =\n"
    "# Base icon size in pixels inside the 44px button (default: 20, range: 12 - 40)\n"
    "size = 20\n";
        
        g_file_set_contents(config_file, default_config, -1, NULL);
        g_print("Created default config at: %s\n", config_file);
    }
    
    // Load config
    GKeyFile *keyfile = g_key_file_new();
    
// Set defaults
config->edge = EDGE_RIGHT;
config->margin = 10;
config->layer = GTK_LAYER_SHELL_LAYER_OVERLAY;
config->exclusive_zone = 0;
config->monitor_name = NULL;
config->auto_scale = TRUE;
config->liquid_glass = FALSE;
config->glass_opacity = 0.55;
config->low_memory = FALSE;
config->card_scale = 0;         // auto
config->ui_scale = 1.0;
config->effective_scale = 1.0;
config->toggle_visibility_bind = g_strdup("Super+Shift+M");
config->toggle_expand_bind = g_strdup("Super+M");
config->notifications_enabled = TRUE;
config->now_playing_enabled = TRUE;
config->visualizer_enabled = TRUE;
config->visualizer_idle_timeout = 30;
config->visualizer_sensitivity = 1.0;
config->vertical_display_enabled = TRUE;
config->vertical_display_scroll_interval = 5;
config->vertical_display_show_text = TRUE;
config->icon_play = NULL;
config->icon_pause = NULL;
config->icon_next = NULL;
config->icon_previous = NULL;
config->icon_size = 20;
config->player_preference = NULL;
config->player_preference_count = 0;

    
    if (g_key_file_load_from_file(keyfile, config_file, G_KEY_FILE_NONE, NULL)) {
        // Load General section
        gchar *edge_str = g_key_file_get_string(keyfile, "General", "edge", NULL);
        
        if (edge_str) {
            if (g_strcmp0(edge_str, "left") == 0) {
                config->edge = EDGE_LEFT;
            } else if (g_strcmp0(edge_str, "top") == 0) {
                config->edge = EDGE_TOP;
            } else if (g_strcmp0(edge_str, "bottom") == 0) {
                config->edge = EDGE_BOTTOM;
            } else {
                config->edge = EDGE_RIGHT;
            }
            g_free(edge_str);
        }
        
        GError *error = NULL;
        gint margin_val = g_key_file_get_integer(keyfile, "General", "margin", &error);
        if (!error) {
            config->margin = (margin_val < 0) ? 0 : margin_val;
        } else {
            g_clear_error(&error);
        }

        gchar *layer_str = g_key_file_get_string(keyfile, "General", "layer", NULL);
        if (layer_str) {
            g_strstrip(layer_str);
            if (g_ascii_strcasecmp(layer_str, "background") == 0) {
                config->layer = GTK_LAYER_SHELL_LAYER_BACKGROUND;
            } else if (g_ascii_strcasecmp(layer_str, "bottom") == 0) {
                config->layer = GTK_LAYER_SHELL_LAYER_BOTTOM;
            } else if (g_ascii_strcasecmp(layer_str, "top") == 0) {
                config->layer = GTK_LAYER_SHELL_LAYER_TOP;
            } else {
                config->layer = GTK_LAYER_SHELL_LAYER_OVERLAY;
            }
            g_free(layer_str);
        }

        gint excl_val = g_key_file_get_integer(keyfile, "General", "exclusive_zone", &error);
        if (!error) {
            config->exclusive_zone = excl_val;
        } else {
            g_clear_error(&error);
        }

        gboolean auto_sc = g_key_file_get_boolean(keyfile, "General", "auto_scale", &error);
        if (!error) {
            config->auto_scale = auto_sc;
        } else {
            g_clear_error(&error);
        }

        gboolean glass = g_key_file_get_boolean(keyfile, "General", "liquid_glass", &error);
        if (!error) {
            config->liquid_glass = glass;
        } else {
            g_clear_error(&error);
        }

        gdouble glass_op = g_key_file_get_double(keyfile, "General", "glass_opacity", &error);
        if (!error) {
            if (glass_op < 0.15) glass_op = 0.15;
            if (glass_op > 0.95) glass_op = 0.95;
            config->glass_opacity = glass_op;
        } else {
            g_clear_error(&error);
        }

        gboolean low_mem = g_key_file_get_boolean(keyfile, "General", "low_memory", &error);
        if (!error) {
            config->low_memory = low_mem;
        } else {
            g_clear_error(&error);
        }

        gchar *mon_str = g_key_file_get_string(keyfile, "General", "monitor", NULL);
        if (mon_str) {
            g_strstrip(mon_str);
            if (mon_str[0] != '\0') {
                config->monitor_name = mon_str;
            } else {
                g_free(mon_str);
            }
        }

        gchar *scale_str = g_key_file_get_string(keyfile, "General", "card_scale", NULL);
        if (scale_str) {
            g_strstrip(scale_str);
            config->card_scale = parse_card_scale_value(scale_str);
            g_free(scale_str);
        }
        
        // Load Keybinds section (optional)
        gchar *vis_bind = g_key_file_get_string(keyfile, "Keybinds", "toggle_visibility", NULL);
        if (vis_bind) {
            g_free(config->toggle_visibility_bind);
            config->toggle_visibility_bind = vis_bind;
        }
        
        gchar *exp_bind = g_key_file_get_string(keyfile, "Keybinds", "toggle_expand", NULL);
        if (exp_bind) {
            g_free(config->toggle_expand_bind);
            config->toggle_expand_bind = exp_bind;
        }
        
        // Load Notifications section (optional)
        gboolean notif_enabled = g_key_file_get_boolean(keyfile, "Notifications", "enabled", &error);
        if (!error) {
            config->notifications_enabled = notif_enabled;
        } else {
            g_clear_error(&error);
        }

        gboolean now_playing = g_key_file_get_boolean(keyfile, "Notifications", "now_playing", &error);
        if (!error) {
            config->now_playing_enabled = now_playing;
        } else {
            g_clear_error(&error);
        }

        // Load Visualizer section (optional)
        gboolean viz_enabled = g_key_file_get_boolean(keyfile, "Visualizer", "enabled", &error);
        if (!error) {
            config->visualizer_enabled = viz_enabled;
        } else {
            g_clear_error(&error);
        }

        gint viz_timeout = g_key_file_get_integer(keyfile, "Visualizer", "idle_timeout", &error);
        if (!error) {
            config->visualizer_idle_timeout = viz_timeout;
            if (config->visualizer_idle_timeout < 0) config->visualizer_idle_timeout = 0;
        } else {
            g_clear_error(&error);
        }

        gdouble viz_sens = g_key_file_get_double(keyfile, "Visualizer", "sensitivity", &error);
        if (!error) {
            if (viz_sens < 0.1) viz_sens = 0.1;
            if (viz_sens > 20.0) viz_sens = 20.0;
            config->visualizer_sensitivity = viz_sens;
        } else {
            g_clear_error(&error);
        }

        gboolean vert_enabled = g_key_file_get_boolean(keyfile, "VerticalDisplay", "enabled", &error);
        if (!error) {
            config->vertical_display_enabled = vert_enabled;
        } else {
            g_clear_error(&error);
        }

        gint vert_timeout = g_key_file_get_integer(keyfile, "VerticalDisplay", "idle_timeout", &error);
        if (!error) {
            config->vertical_display_scroll_interval = vert_timeout;
            if (config->vertical_display_scroll_interval < 0) config->vertical_display_scroll_interval = 0;
        } else {
            g_clear_error(&error);
        }

        gboolean vert_text = g_key_file_get_boolean(keyfile, "VerticalDisplay", "show_text", &error);
        if (!error) {
            config->vertical_display_show_text = vert_text;
        } else {
            g_clear_error(&error);
        }

        // Load optional custom [Icons] section
        load_icons_from_keyfile(keyfile, config);

        // Load MusicPlayer section
        gchar *player_pref_str = g_key_file_get_string(keyfile, "MusicPlayer", "preference", &error);
        if (!error && player_pref_str && strlen(player_pref_str) > 0) {
            // Split by comma and trim whitespace
            gchar **raw_list = g_strsplit(player_pref_str, ",", -1);
            gint raw_count = g_strv_length(raw_list);

            // Count non-empty entries
            gint valid_count = 0;
            for (gint i = 0; i < raw_count; i++) {
                gchar *trimmed = g_strstrip(g_strdup(raw_list[i]));
                if (strlen(trimmed) > 0) {
                    valid_count++;
                }
                g_free(trimmed);
            }

            // Allocate array for valid entries
            if (valid_count > 0) {
                config->player_preference = g_new0(gchar*, valid_count + 1);  // NULL-terminated
                config->player_preference_count = valid_count;

                gint idx = 0;
                for (gint i = 0; i < raw_count; i++) {
                    gchar *trimmed = g_strstrip(g_strdup(raw_list[i]));
                    if (strlen(trimmed) > 0) {
                        config->player_preference[idx++] = trimmed;  // Transfer ownership
                    } else {
                        g_free(trimmed);
                    }
                }

                g_print("Player preference: ");
                for (gint i = 0; i < config->player_preference_count; i++) {
                    g_print("%s%s", config->player_preference[i],
                           i < config->player_preference_count - 1 ? ", " : "");
                }
                g_print("\n");
            }

            g_strfreev(raw_list);
        } else {
            g_clear_error(&error);
        }
        g_free(player_pref_str);
    }
    config->is_vertical = (config->edge == EDGE_RIGHT || config->edge == EDGE_LEFT);
    
    g_key_file_free(keyfile);
    g_free(config_file);
    g_free(config_dir);
    
    g_print("Layout: %s edge (%s)\n",
            config->edge == EDGE_RIGHT ? "right" :
            config->edge == EDGE_LEFT ? "left" :
            config->edge == EDGE_TOP ? "top" : "bottom",
            config->is_vertical ? "vertical" : "horizontal");
    
    return config;
}

void layout_free_config(LayoutConfig *config) {
    if (config) {
        g_free(config->monitor_name);
        g_free(config->toggle_visibility_bind);
        g_free(config->toggle_expand_bind);
        g_free(config->icon_play);
        g_free(config->icon_pause);
        g_free(config->icon_next);
        g_free(config->icon_previous);
        if (config->player_preference) {
            g_strfreev(config->player_preference);
        }
        g_free(config);
    }
}

// ========================================
// WINDOW SETUP
// ========================================

void layout_setup_window_anchors(GtkWindow *window, LayoutConfig *config) {
    // Set anchors based on edge
    gtk_layer_set_anchor(window, GTK_LAYER_SHELL_EDGE_RIGHT, config->edge == EDGE_RIGHT);
    gtk_layer_set_anchor(window, GTK_LAYER_SHELL_EDGE_LEFT, config->edge == EDGE_LEFT);
    gtk_layer_set_anchor(window, GTK_LAYER_SHELL_EDGE_TOP, config->edge == EDGE_TOP);
    gtk_layer_set_anchor(window, GTK_LAYER_SHELL_EDGE_BOTTOM, config->edge == EDGE_BOTTOM);
    
    // Set margin
    if (config->edge == EDGE_RIGHT) {
        gtk_layer_set_margin(window, GTK_LAYER_SHELL_EDGE_RIGHT, config->margin);
    } else if (config->edge == EDGE_LEFT) {
        gtk_layer_set_margin(window, GTK_LAYER_SHELL_EDGE_LEFT, config->margin);
    } else if (config->edge == EDGE_TOP) {
        gtk_layer_set_margin(window, GTK_LAYER_SHELL_EDGE_TOP, config->margin);
    } else {
        gtk_layer_set_margin(window, GTK_LAYER_SHELL_EDGE_BOTTOM, config->margin);
    }
}

// ========================================
// CONTROL BAR
// ========================================

GtkWidget* layout_create_control_bar(LayoutConfig *config,
                                      GtkWidget **prev_btn,
                                      GtkWidget **play_btn,
                                      GtkWidget **next_btn,
                                      GtkWidget **expand_btn) {
    gdouble s = (config && config->ui_scale > 0.0) ? config->ui_scale : 1.0;
    GtkOrientation orientation = config->is_vertical ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL;
    GtkWidget *control_bar = gtk_box_new(orientation, (gint)round(8.0 * s));

    gtk_widget_add_css_class(control_bar, config->is_vertical ? "control-container" : "control-container-horizontal");
    gtk_widget_set_halign(control_bar, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(control_bar, GTK_ALIGN_CENTER);
    gtk_widget_set_hexpand(control_bar, FALSE);
    gtk_widget_set_vexpand(control_bar, FALSE);

    if (config->is_vertical) {
        gtk_widget_set_size_request(control_bar, (gint)round(70.0 * s), (gint)round(240.0 * s));
    } else {
        gtk_widget_set_size_request(control_bar, (gint)round(240.0 * s), (gint)round(60.0 * s));
    }

    gtk_box_append(GTK_BOX(control_bar), *prev_btn);
    gtk_box_append(GTK_BOX(control_bar), *play_btn);
    gtk_box_append(GTK_BOX(control_bar), *next_btn);
    gtk_box_append(GTK_BOX(control_bar), *expand_btn);

    return control_bar;
}

// ========================================
// EXPANDED SECTION
// ========================================

GtkWidget* layout_create_expanded_section(LayoutConfig *config, ExpandedWidgets *widgets) {
    GtkWidget *expanded_section;
    gdouble scale = (config && config->effective_scale > 0.0) ? config->effective_scale : 1.0;

    if (config->is_vertical) {
        expanded_section = gtk_box_new(GTK_ORIENTATION_VERTICAL, (gint)round(8 * scale));
        gtk_widget_add_css_class(expanded_section, "expanded-section");
        gtk_widget_set_halign(expanded_section, GTK_ALIGN_CENTER);
        gtk_widget_set_valign(expanded_section, GTK_ALIGN_CENTER);

        gtk_box_append(GTK_BOX(expanded_section), widgets->album_cover);
        gtk_box_append(GTK_BOX(expanded_section), widgets->source_label);
        gtk_box_append(GTK_BOX(expanded_section), widgets->track_title);
        gtk_box_append(GTK_BOX(expanded_section), widgets->artist_label);
        gtk_box_append(GTK_BOX(expanded_section), widgets->progress_bar);
        gtk_box_append(GTK_BOX(expanded_section), widgets->time_remaining);

    } else {
        expanded_section = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, (gint)round(12 * scale));
        gtk_widget_add_css_class(expanded_section, "expanded-section-horizontal");
        gtk_widget_set_halign(expanded_section, GTK_ALIGN_CENTER);
        gtk_widget_set_valign(expanded_section, GTK_ALIGN_CENTER);

        GtkWidget *info_panel = gtk_box_new(GTK_ORIENTATION_VERTICAL, (gint)round(4 * scale));
        gtk_widget_set_valign(info_panel, GTK_ALIGN_CENTER);

        gtk_label_set_xalign(GTK_LABEL(widgets->source_label), 0.0);
        gtk_label_set_xalign(GTK_LABEL(widgets->track_title), 0.0);
        gtk_label_set_xalign(GTK_LABEL(widgets->artist_label), 0.0);
        gtk_label_set_xalign(GTK_LABEL(widgets->time_remaining), 0.0);

        gtk_label_set_max_width_chars(GTK_LABEL(widgets->track_title), 25);
        gtk_label_set_max_width_chars(GTK_LABEL(widgets->artist_label), 25);
        gtk_widget_set_size_request(widgets->progress_bar,
                                    (gint)round(180 * scale),
                                    (gint)round(16 * scale));

        gtk_box_append(GTK_BOX(info_panel), widgets->source_label);
        gtk_box_append(GTK_BOX(info_panel), widgets->track_title);
        gtk_box_append(GTK_BOX(info_panel), widgets->artist_label);
        gtk_box_append(GTK_BOX(info_panel), widgets->progress_bar);
        gtk_box_append(GTK_BOX(info_panel), widgets->time_remaining);

        gtk_box_append(GTK_BOX(expanded_section), widgets->album_cover);
        gtk_box_append(GTK_BOX(expanded_section), info_panel);
    }

    return expanded_section;
}

// ========================================
// MAIN CONTAINER
// ========================================

GtkWidget* layout_create_main_container(LayoutConfig *config,
                                         GtkWidget *control_bar,
                                         GtkWidget *revealer) {
    GtkOrientation orientation = config->is_vertical ? GTK_ORIENTATION_HORIZONTAL : GTK_ORIENTATION_VERTICAL;
    GtkWidget *main_container = gtk_box_new(orientation, 0);
    
    gtk_widget_add_css_class(main_container, "main-container");
    gtk_widget_set_hexpand(main_container, FALSE);
    gtk_widget_set_vexpand(main_container, FALSE);
    
    if (config->is_vertical) {
        // Vertical: control bar on edge, revealer slides outward
        gtk_box_append(GTK_BOX(main_container), control_bar);
        gtk_box_append(GTK_BOX(main_container), revealer);
    } else {
        // Horizontal: order depends on top or bottom
        if (config->edge == EDGE_TOP) {
            gtk_box_append(GTK_BOX(main_container), control_bar);
            gtk_box_append(GTK_BOX(main_container), revealer);
        } else {
            gtk_box_append(GTK_BOX(main_container), revealer);
            gtk_box_append(GTK_BOX(main_container), control_bar);
        }
    }
    
    return main_container;
}

// ========================================
// HELPER FUNCTIONS
// ========================================

const gchar* layout_get_expand_icon(LayoutConfig *config, gboolean is_expanded) {
    if (config->is_vertical) {
        return is_expanded ? "arrow-right.svg" : "arrow-left.svg";
    } else {
        if (config->edge == EDGE_TOP) {
            return is_expanded ? "arrow-up.svg" : "arrow-down.svg";
        } else {
            return is_expanded ? "arrow-down.svg" : "arrow-up.svg";
        }
    }
}

GtkRevealerTransitionType layout_get_transition_type(LayoutConfig *config) {
    if (config->is_vertical) {
        return GTK_REVEALER_TRANSITION_TYPE_SLIDE_RIGHT;
    } else {
        if (config->edge == EDGE_TOP) {
            return GTK_REVEALER_TRANSITION_TYPE_SLIDE_DOWN;
        } else {
            return GTK_REVEALER_TRANSITION_TYPE_SLIDE_UP;
        }
    }
}
