/*
 * zm_paths.c - Filesystem and path helpers for the Linux Zombies Manager.
 */
#include "zm_paths.h"
#include "zm_actions.h"

#include <glib/gstdio.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

char *zm_paths_home(void)
{
    return g_strdup(g_get_home_dir());
}

char *zm_paths_config_dir(void)
{
    return g_build_filename(g_get_user_config_dir(), ZM_APP_ID, NULL);
}

char *zm_paths_config_file(void)
{
    char *dir = zm_paths_config_dir();
    char *file = g_build_filename(dir, ZM_CONFIG_FILE_NAME, NULL);
    g_free(dir);
    return file;
}

char *zm_paths_state_dir(void)
{
    /* glib 2.72+ provides g_get_user_state_dir(); fall back to the XDG default
     * if built against an older GLib so the project remains easy to compile. */
#ifdef GLIB_CHECK_VERSION
#if GLIB_CHECK_VERSION(2, 72, 0)
    const char *base = g_get_user_state_dir();
#else
    const char *base = NULL;
#endif
#else
    const char *base = NULL;
#endif
    if (base == NULL || *base == '\0') {
        const char *xdg = g_getenv("XDG_STATE_HOME");
        if (xdg != NULL && *xdg != '\0') {
            base = xdg;
        } else {
            static char fallback[4096];
            snprintf(fallback, sizeof(fallback), "%s/.local/state", g_get_home_dir());
            base = fallback;
        }
    }
    return g_build_filename(base, ZM_APP_ID, NULL);
}

char *zm_paths_log_dir(void)
{
    char *state = zm_paths_state_dir();
    char *logs = g_build_filename(state, ZM_LOG_DIR_NAME, NULL);
    g_free(state);
    return logs;
}

char *zm_paths_manager_log_file(void)
{
    char *dir = zm_paths_log_dir();
    char *file = g_build_filename(dir, ZM_MANAGER_LOG_FILE, NULL);
    g_free(dir);
    return file;
}

char *zm_paths_mod_log_file(void)
{
    char *dir = zm_paths_log_dir();
    char *file = g_build_filename(dir, ZM_MOD_LOG_FILE_NAME, NULL);
    g_free(dir);
    return file;
}

char *zm_paths_injector_log_file(void)
{
    char *dir = zm_paths_log_dir();
    char *file = g_build_filename(dir, "injector.log", NULL);
    g_free(dir);
    return file;
}

char *zm_paths_default_game_dir(void)
{
    char *prefix = zm_paths_default_wine_prefix();
    char *game = g_build_filename(prefix, ZM_DEFAULT_GAME_SUBDIR, NULL);
    g_free(prefix);
    return game;
}

char *zm_paths_default_wine_prefix(void)
{
    return zm_paths_expand(ZM_DEFAULT_WINE_PREFIX);
}

char *zm_paths_expand(const char *path)
{
    if (path == NULL) {
        return g_strdup("");
    }
    if (path[0] != '~') {
        return g_strdup(path);
    }
    /* Expand only "~" and "~/..." (not "~otheruser") to keep behavior simple
     * and predictable in configuration files. */
    if (path[1] != '\0' && path[1] != '/') {
        return g_strdup(path);
    }
    const char *home = g_get_home_dir();
    if (path[1] == '\0') {
        return g_strdup(home);
    }
    return g_build_filename(home, path + 2, NULL);
}

char *zm_paths_join(const char *a, const char *b)
{
    if (a == NULL) {
        a = "";
    }
    if (b == NULL) {
        b = "";
    }
    return g_build_filename(a, b, NULL);
}

char *zm_paths_to_wine(const char *linux_path)
{
    if (linux_path == NULL) {
        return g_strdup("");
    }
    /* Already a drive path (e.g. "C:\..." or "Z:\..."): copy verbatim. */
    if (g_ascii_isalpha(linux_path[0]) && linux_path[1] == ':') {
        return g_strdup(linux_path);
    }
    GString *out = g_string_new("Z:");
    for (const char *p = linux_path; *p != '\0'; ++p) {
        if (*p == '/') {
            g_string_append_c(out, '\\');
        } else {
            g_string_append_c(out, *p);
        }
    }
    return g_string_free(out, FALSE);
}

gboolean zm_paths_ensure_dir(const char *path, GError **error)
{
    if (path == NULL || *path == '\0') {
        g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
                    "Cannot create an empty directory path");
        return FALSE;
    }
    if (g_mkdir_with_parents(path, 0755) != 0) {
        int saved = errno;
        g_set_error(error, G_FILE_ERROR, g_file_error_from_errno(saved),
                    "Unable to create directory %s: %s", path, g_strerror(saved));
        return FALSE;
    }
    return TRUE;
}

gboolean zm_paths_file_exists(const char *path)
{
    return path != NULL && *path != '\0' && g_file_test(path, G_FILE_TEST_IS_REGULAR);
}

char *zm_paths_exe_dir(void)
{
    char *exe = g_file_read_link("/proc/self/exe", NULL);
    if (exe == NULL) {
        return NULL;
    }
    char *dir = g_path_get_dirname(exe);
    g_free(exe);
    return dir;
}

char *zm_paths_find_resource(const char *name)
{
    if (name == NULL || *name == '\0') {
        return NULL;
    }

    /* 1. Explicit override is handy for development and tests. */
    const char *override = g_getenv("ZOMBIES_MANAGER_RESOURCE_DIR");
    if (override != NULL && *override != '\0') {
        char *candidate = g_build_filename(override, name, NULL);
        if (zm_paths_file_exists(candidate)) {
            return candidate;
        }
        g_free(candidate);
    }

    char *exe_dir = zm_paths_exe_dir();
    if (exe_dir != NULL) {
        /* 2. Build tree layout: all binaries live beside the manager. */
        char *candidate = g_build_filename(exe_dir, name, NULL);
        if (zm_paths_file_exists(candidate)) {
            g_free(exe_dir);
            return candidate;
        }
        g_free(candidate);

        /* 3. Installed layout: ~/.local/bin/zombies-manager and
         *    ~/.local/share/blackops-zombies-manager/<artifact>. */
        char *share = g_build_filename(exe_dir, "..", "share", ZM_APP_ID, name, NULL);
        char *canon = g_canonicalize_filename(share, NULL);
        g_free(share);
        if (canon != NULL && zm_paths_file_exists(canon)) {
            g_free(exe_dir);
            return canon;
        }
        g_free(canon);
        g_free(exe_dir);
    }

    /* 4. Last resort: return the bare name so callers can produce a useful
     *    "not found" message. */
    return g_strdup(name);
}

void zm_log_manager(const char *fmt, ...)
{
    char *log_path = zm_paths_manager_log_file();
    char *log_dir = zm_paths_log_dir();
    if (log_path != NULL && log_dir != NULL) {
        if (g_mkdir_with_parents(log_dir, 0755) == 0) {
            FILE *fp = fopen(log_path, "a");
            if (fp != NULL) {
                GDateTime *now = g_date_time_new_now_local();
                char *stamp = now != NULL ? g_date_time_format(now, "%Y-%m-%d %H:%M:%S")
                                          : g_strdup("?");
                va_list ap;
                va_start(ap, fmt);
                char *message = g_strdup_vprintf(fmt, ap);
                va_end(ap);
                fprintf(fp, "[%s] %s\n", stamp, message != NULL ? message : "");
                fflush(fp);
                fclose(fp);
                g_free(message);
                g_free(stamp);
                if (now != NULL) {
                    g_date_time_unref(now);
                }
            }
        }
    }
    g_free(log_path);
    g_free(log_dir);
}
