/*
 * zm_launcher.h - Spawns the Wine game and injector helper as detached child
 *                 processes and records human-readable status.
 */
#ifndef ZM_LAUNCHER_H
#define ZM_LAUNCHER_H

#include <glib.h>
#include <sys/types.h>
#include "zm_launch.h"

typedef struct ZmLauncher {
    gboolean game_spawned;
    gboolean injector_spawned;
    GPid     game_pid;       /* informational only; process may double-fork */
    GPid     injector_pid;
    char    *last_message;   /* newly allocated status string */
} ZmLauncher;

void zm_launcher_init(ZmLauncher *launcher);
void zm_launcher_clear(ZmLauncher *launcher);

/* Spawn game (and injector when options->inject_overlay is TRUE).
 * Fills *error and returns FALSE if the game process could not be spawned. */
gboolean zm_launcher_start(ZmLauncher *launcher, const ZmLaunchOptions *opt, GError **error);

/* Spawn only the injector against an already-running game. */
gboolean zm_launcher_inject(ZmLauncher *launcher, const ZmLaunchOptions *opt, GError **error);

/* Convenience wrapper around zm_process_find_pid("BlackOps.exe"). */
pid_t zm_launcher_game_pid(void);

/* Return the last non-empty line of the injector log (newly allocated, or
 * NULL if the log does not exist yet). Used by the UI status line. */
char *zm_launcher_read_injector_status(void);

#endif /* ZM_LAUNCHER_H */
