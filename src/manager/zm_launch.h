/*
 * zm_launch.h - Pure command-line and environment construction for launching
 *               Black Ops under Wine and running the injector helper.
 *
 * Keeping this module free of GTK and process spawning makes the exact command
 * line unit-testable and printable via `--print-command`.
 */
#ifndef ZM_LAUNCH_H
#define ZM_LAUNCH_H

#include <glib.h>

typedef struct ZmLaunchOptions {
    const char *game_dir;          /* Linux path to the Black Ops folder */
    const char *wine_prefix;       /* Linux path to the Wine prefix */
    const char *wine_binary;       /* "wine" or full path */
    const char *map_id;            /* NULL/empty = boot to main menu */
    const char *injector_path;     /* Linux path to injector.exe */
    const char *dll_path;          /* Linux path to zombies_modmenu.dll */
    const char *config_path;       /* Linux config.ini path (optional) */
    const char *mod_log_path;      /* Linux modmenu.log path (optional) */
    const char *injector_log_path; /* Linux injector.log path (optional) */

    gboolean fullscreen;           /* pass +set r_fullscreen 1/0 */
    gboolean enable_console;       /* pass +set monkeytoy 0 */
    gboolean inject_overlay;       /* start injector after game launch */
    int      wait_seconds;         /* injector --wait value (<=0 -> 60) */
} ZmLaunchOptions;

/* Each returns a NULL-terminated string vector allocated with g_new; free
 * with g_strfreev(). */
char **zm_launch_build_game_argv(const ZmLaunchOptions *opt);
char **zm_launch_build_injector_argv(const ZmLaunchOptions *opt);
char **zm_launch_build_env(const ZmLaunchOptions *opt);

/* Shell-quoted multi-line preview: "cd '<game_dir>' && ENV=... wine ...". */
char *zm_launch_print_command(const ZmLaunchOptions *opt);

/* Shell-quote one argument into a newly allocated string. */
char *zm_launch_shell_quote(const char *arg);

/* Remove `seta monkeytoy "0"` (enable=TRUE) or `"1"` in
 * <game_dir>/players/config.cfg. Missing config file is treated as a no-op
 * success; write failures set *error and return FALSE. */
gboolean zm_launch_set_monkeytoy(const char *game_dir, gboolean enable, GError **error);

/* Apply Wine/wined3d compatibility tweaks to players/config.cfg:
 * disable depth-of-field ADS blur (r_dof_enable=0), blur allowance
 * (r_blur_allowed=0) and motion blur (r_motionblur_enable=0). Missing config
 * file is a no-op success. */
gboolean zm_launch_apply_wine_graphics_fixes(const char *game_dir, GError **error);

#endif /* ZM_LAUNCH_H */
