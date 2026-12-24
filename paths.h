#ifndef PATHS_H
#define PATHS_H

#include <glib.h>

// Find icon file in local, user, or system directories
// Returns newly allocated string - caller must free with free_path()
gchar* get_icon_path(const gchar *icon_name);

// Find style.css in local, user, or system directories
// Returns newly allocated string - caller must free with free_path()
gchar* get_style_path(void);

// Helper to free paths returned by get_*_path functions
void free_path(gchar *path);

// Free cached path lookup state on shutdown
void paths_cleanup(void);

#endif // PATHS_H
