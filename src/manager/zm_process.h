/*
 * zm_process.h - Minimal /proc based process detection for the manager.
 */
#ifndef ZM_PROCESS_H
#define ZM_PROCESS_H

#include <glib.h>
#include <sys/types.h>

/* Find the first running process whose executable name matches `name`
 * (case-insensitive, e.g. "BlackOps.exe"). Wine game processes expose the
 * executable's basename via /proc/<pid>/comm on the tested setup; a cmdline
 * fallback handles launchers whose argv[0] contains the full Windows path.
 * On success writes the PID to *pid_out (when non-NULL) and returns TRUE. */
gboolean zm_process_find_pid(const char *name, pid_t *pid_out);

/* TRUE if pid exists in /proc and, when name is non-NULL, still matches. */
gboolean zm_process_is_running(pid_t pid, const char *name);

#endif /* ZM_PROCESS_H */
