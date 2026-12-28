/*
 * zm_paths.h - Filesystem and path helpers for the Linux Zombies Manager.
 *
 * Handles XDG config/state paths, Wine Z:\ path conversion, directory
 * creation and the small manager log file. No GTK widgets are used here so
 * the functions can be unit-tested from a console test binary.
 */
#ifndef ZM_PATHS_H
#define ZM_PATHS_H

#include <glib.h>

/* Return newly allocated absolute paths; caller frees with g_free(). */
char *zm_paths_home(void);
char *zm_paths_config_dir(void);
char *zm_paths_config_file(void);
char *zm_paths_state_dir(void);
char *zm_paths_log_dir(void);
char *zm_paths_manager_log_file(void);
char *zm_paths_mod_log_file(void);
char *zm_paths_injector_log_file(void);
char *zm_paths_default_game_dir(void);
char *zm_paths_default_wine_prefix(void);

/* Expand a leading "~" or "~/" against the user's home directory. Always
 * returns a newly allocated string (even for NULL or empty input). */
char *zm_paths_expand(const char *path);

/* Join two path components and return a newly allocated string. */
char *zm_paths_join(const char *a, const char *b);

/* Convert an absolute POSIX path (/home/x/...) to a Wine drive path
 * (Z:\home\x\...). If the input already looks like a Windows drive path it is
 * returned unchanged as a copy. */
char *zm_paths_to_wine(const char *linux_path);

/* Ensure a directory (and missing parents) exists. Returns TRUE on success.
 * On failure fills *error when non-NULL. */
gboolean zm_paths_ensure_dir(const char *path, GError **error);

/* Convenience predicate: TRUE if path exists and is a regular file. */
gboolean zm_paths_file_exists(const char *path);

/* Directory that contains the currently running manager executable (the
 * directory holding /proc/self/exe). Newly allocated, or NULL on failure. */
char *zm_paths_exe_dir(void);

/* Locate a companion artifact (injector.exe, zombies_modmenu.dll, icon).
 * Search order: $ZOMBIES_MANAGER_RESOURCE_DIR, executable directory,
 * <exe dir>/../share/blackops-zombies-manager. Returns newly allocated path
 * even if the file does not exist (caller may check), or NULL on OOM. */
char *zm_paths_find_resource(const char *name);

/* Append a timestamped line to the manager log. Best-effort: never fails the
 * application if the log directory is not writable. */
void zm_log_manager(const char *fmt, ...) G_GNUC_PRINTF(1, 2);

#endif /* ZM_PATHS_H */
