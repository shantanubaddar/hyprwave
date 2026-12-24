#ifndef LAYOUT_H
#define LAYOUT_H

#include <gtk/gtk.h>
#include <gtk4-layer-shell.h>

typedef enum {
    EDGE_RIGHT,
    EDGE_LEFT,
    EDGE_TOP,
    EDGE_BOTTOM
} ScreenEdge;

typedef struct {
    ScreenEdge edge;
    int margin;
    GtkLayerShellLayer layer;   // background, bottom, top, or overlay (default: overlay)
    int exclusive_zone;         // 0 = respect other bars, -1 = overlap everything
    gboolean is_vertical;
    gchar *monitor_name;        // Optional output connector (e.g. "DP-1", "eDP-1"), NULL = default
    gboolean auto_scale;        // Auto-adjust whole UI from screen size (768p baseline)
    gboolean liquid_glass;      // macOS Liquid Glass translucent/specular styling
    gdouble glass_opacity;      // Liquid Glass frost opacity (0.15 - 0.95, default 0.55)
    gboolean low_memory;        // Opt-in software Cairo renderer for lower RAM usage
    gint card_scale;            // 0 = auto (1x of ui_scale), 1..4 = expanded card ratio
    gdouble ui_scale;           // Global UI scale (control bar, buttons, visualizer, notifications)
    gdouble effective_scale;    // Effective expanded card scale (ui_scale * card_scale, safely capped)
    gchar *toggle_visibility_bind;
    gchar *toggle_expand_bind;
    gboolean notifications_enabled;
    gboolean now_playing_enabled;
    gboolean visualizer_enabled;
    gint visualizer_idle_timeout;
    gdouble visualizer_sensitivity;  // Multiplier on visualizer gain (default 1.0)
    gboolean vertical_display_enabled;
    gint vertical_display_scroll_interval;
    gboolean vertical_display_show_text;  // Show scrolling track/artist text in vertical idle mode
    gchar *icon_play;           // Optional custom icon path (PNG/SVG/etc.) for play button
    gchar *icon_pause;          // Optional custom icon path for pause button
    gchar *icon_next;           // Optional custom icon path for next button
    gchar *icon_previous;       // Optional custom icon path for previous button
    gint icon_size;             // Base icon pixel size inside buttons (12 - 40, default 20)
    gchar **player_preference;
    gint player_preference_count;
} LayoutConfig;

// Config functions
LayoutConfig* layout_load_config(void);
void layout_free_config(LayoutConfig *config);
gint layout_load_card_scale_only(void);
gboolean layout_load_liquid_glass_only(void);
gdouble layout_load_glass_opacity_only(void);
gboolean layout_load_low_memory_only(void);
void layout_reload_custom_icons(LayoutConfig *config);
gdouble layout_compute_effective_scale(LayoutConfig *config, GdkMonitor *monitor);
GdkMonitor* layout_find_monitor(const gchar *monitor_name);

// Window setup
void layout_setup_window_anchors(GtkWindow *window, LayoutConfig *config);

// Container builders
GtkWidget* layout_create_control_bar(LayoutConfig *config,
                                      GtkWidget **prev_btn,
                                      GtkWidget **play_btn,
                                      GtkWidget **next_btn,
                                      GtkWidget **expand_btn);

typedef struct {
    GtkWidget *album_cover;
    GtkWidget *source_label;
    GtkWidget *track_title;
    GtkWidget *artist_label;
    GtkWidget *progress_bar;
    GtkWidget *time_remaining;
} ExpandedWidgets;

GtkWidget* layout_create_expanded_section(LayoutConfig *config, ExpandedWidgets *widgets);

GtkWidget* layout_create_main_container(LayoutConfig *config,
                                         GtkWidget *control_bar,
                                         GtkWidget *revealer);

// Helpers
const gchar* layout_get_expand_icon(LayoutConfig *config, gboolean is_expanded);
GtkRevealerTransitionType layout_get_transition_type(LayoutConfig *config);

#endif // LAYOUT_H
