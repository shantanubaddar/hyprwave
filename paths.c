#include "paths.h"
#include <stdio.h>

static gchar *cached_icon_dir = NULL;

static const gchar* resolve_icon_dir(void) {
    if (cached_icon_dir) {
        return cached_icon_dir;
    }

    // Try 1: Local directory (for development - running ./hyprwave)
    if (g_file_test("icons", G_FILE_TEST_IS_DIR)) {
        cached_icon_dir = g_strdup("icons");
        return cached_icon_dir;
    }

    // Try 2: User local install (~/.local/share/hyprwave/icons/)
    gchar *user_dir = g_build_filename(g_get_user_data_dir(), "hyprwave", "icons", NULL);
    if (g_file_test(user_dir, G_FILE_TEST_IS_DIR)) {
        cached_icon_dir = user_dir;
        return cached_icon_dir;
    }
    g_free(user_dir);

    // Try 3: System install (/usr/share/hyprwave/icons/)
    if (g_file_test("/usr/share/hyprwave/icons", G_FILE_TEST_IS_DIR)) {
        cached_icon_dir = g_strdup("/usr/share/hyprwave/icons");
        return cached_icon_dir;
    }

    return NULL;
}

gchar* get_icon_path(const gchar *icon_name) {
    if (!icon_name) return NULL;

    // Fast path: cached icon directory
    const gchar *base_dir = resolve_icon_dir();
    if (base_dir) {
        gchar *path = g_build_filename(base_dir, icon_name, NULL);
        if (g_file_test(path, G_FILE_TEST_EXISTS)) {
            return path;
        }
        g_free(path);
    }

    // Fallback search across all standard locations
    gchar *path = g_strdup_printf("icons/%s", icon_name);
    if (g_file_test(path, G_FILE_TEST_EXISTS)) {
        return path;
    }
    g_free(path);

    path = g_build_filename(g_get_user_data_dir(), "hyprwave", "icons", icon_name, NULL);
    if (g_file_test(path, G_FILE_TEST_EXISTS)) {
        return path;
    }
    g_free(path);

    path = g_strdup_printf("/usr/share/hyprwave/icons/%s", icon_name);
    if (g_file_test(path, G_FILE_TEST_EXISTS)) {
        return path;
    }
    g_free(path);

    g_printerr("Warning: Icon not found: %s\n", icon_name);
    return g_strdup_printf("icons/%s", icon_name);
}

gchar* get_style_path(void) {
    gchar *path = NULL;

    // Try 1: Local directory
    path = g_strdup("style.css");
    if (g_file_test(path, G_FILE_TEST_EXISTS)) {
        return path;
    }
    g_free(path);

    // Try 2: User local install
    path = g_build_filename(g_get_user_data_dir(), "hyprwave", "style.css", NULL);
    if (g_file_test(path, G_FILE_TEST_EXISTS)) {
        return path;
    }
    g_free(path);

    // Try 3: System install
    path = g_strdup("/usr/share/hyprwave/style.css");
    if (g_file_test(path, G_FILE_TEST_EXISTS)) {
        return path;
    }
    g_free(path);

    g_printerr("Warning: style.css not found in any location\n");
    return g_strdup("style.css");
}

void free_path(gchar *path) {
    g_free(path);
}

void paths_cleanup(void) {
    g_clear_pointer(&cached_icon_dir, g_free);
}
