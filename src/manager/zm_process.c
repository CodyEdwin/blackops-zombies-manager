/*
 * zm_process.c - Minimal /proc based process detection for the manager.
 */
#include "zm_process.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Return the basename of a Windows or POSIX path (caller frees). */
static char *path_basename_any(const char *path)
{
    if (path == NULL) {
        return g_strdup("");
    }
    const char *slash = strrchr(path, '/');
    const char *backslash = strrchr(path, '\\');
    const char *sep = slash;
    if (backslash != NULL && (sep == NULL || backslash > sep)) {
        sep = backslash;
    }
    return g_strdup(sep != NULL ? sep + 1 : path);
}

static gboolean comm_matches(pid_t pid, const char *name)
{
    char path[64];
    snprintf(path, sizeof(path), "/proc/%d/comm", (int)pid);
    char *contents = NULL;
    gsize length = 0;
    if (!g_file_get_contents(path, &contents, &length, NULL)) {
        return FALSE;
    }
    g_strstrip(contents);
    gboolean match = g_ascii_strcasecmp(contents, name) == 0;
    g_free(contents);
    return match;
}

/* Fallback for processes whose comm is e.g. "wine" or "wine64-preloader":
 * inspect argv[0] (and argv[1] when argv[0] looks like wine) for the game
 * executable basename. */
static gboolean cmdline_matches(pid_t pid, const char *name)
{
    char path[64];
    snprintf(path, sizeof(path), "/proc/%d/cmdline", (int)pid);
    char *contents = NULL;
    gsize length = 0;
    if (!g_file_get_contents(path, &contents, &length, NULL)) {
        return FALSE;
    }
    gboolean match = FALSE;
    if (length > 0) {
        const char *arg0 = contents;
        const char *arg1 = NULL;
        size_t len0 = strlen(arg0);
        if (len0 + 1 < length) {
            arg1 = contents + len0 + 1;
        }
        char *base0 = path_basename_any(arg0);
        if (g_ascii_strcasecmp(base0, name) == 0) {
            match = TRUE;
        } else if (arg1 != NULL && *arg1 != '\0' &&
                   g_str_has_prefix(base0, "wine")) {
            char *base1 = path_basename_any(arg1);
            if (g_ascii_strcasecmp(base1, name) == 0) {
                match = TRUE;
            }
            g_free(base1);
        }
        g_free(base0);
    }
    g_free(contents);
    return match;
}

gboolean zm_process_find_pid(const char *name, pid_t *pid_out)
{
    if (name == NULL || *name == '\0') {
        return FALSE;
    }
    GDir *proc = g_dir_open("/proc", 0, NULL);
    if (proc == NULL) {
        return FALSE;
    }
    gboolean found = FALSE;
    const char *entry = NULL;
    while ((entry = g_dir_read_name(proc)) != NULL) {
        if (!g_ascii_isdigit(entry[0])) {
            continue;
        }
        char *end = NULL;
        long value = strtol(entry, &end, 10);
        if (end == NULL || *end != '\0' || value <= 0) {
            continue;
        }
        pid_t pid = (pid_t)value;
        if (comm_matches(pid, name) || cmdline_matches(pid, name)) {
            if (pid_out != NULL) {
                *pid_out = pid;
            }
            found = TRUE;
            break;
        }
    }
    g_dir_close(proc);
    return found;
}

gboolean zm_process_is_running(pid_t pid, const char *name)
{
    if (pid <= 0) {
        return FALSE;
    }
    char proc_dir[64];
    snprintf(proc_dir, sizeof(proc_dir), "/proc/%d", (int)pid);
    if (!g_file_test(proc_dir, G_FILE_TEST_IS_DIR)) {
        return FALSE;
    }
    if (name != NULL && *name != '\0') {
        return comm_matches(pid, name) || cmdline_matches(pid, name);
    }
    return TRUE;
}
