/*
 * zm_launcher.c - Spawns the Wine game and injector helper.
 */
#include "zm_launcher.h"
#include "zm_paths.h"
#include "zm_process.h"

#include <gio/gio.h>
#include <glib/gstdio.h>
#include <string.h>

void zm_launcher_init(ZmLauncher *launcher)
{
    if (launcher == NULL) {
        return;
    }
    memset(launcher, 0, sizeof(*launcher));
}

void zm_launcher_clear(ZmLauncher *launcher)
{
    if (launcher == NULL) {
        return;
    }
    g_free(launcher->last_message);
    launcher->last_message = NULL;
    launcher->game_spawned = FALSE;
    launcher->injector_spawned = FALSE;
    launcher->game_pid = 0;
    launcher->injector_pid = 0;
}

static void set_message(ZmLauncher *launcher, const char *message)
{
    if (launcher == NULL) {
        zm_log_manager("%s", message);
        return;
    }
    g_free(launcher->last_message);
    launcher->last_message = g_strdup(message);
    zm_log_manager("%s", message);
}

/* Remove the game's crash marker (__BlackOps under each user's Local AppData).
 * Black Ops shows a modal "Run In Safe Mode?" dialog when that 4-byte marker
 * exists from an unclean exit. Removing it before launch skips the prompt so
 * the manager can start the game unattended; it does not alter game binaries
 * or saves. */
static void clear_crash_markers(const char *wine_prefix)
{
    if (wine_prefix == NULL || *wine_prefix == '\0') {
        return;
    }
    char *users_dir = g_build_filename(wine_prefix, "drive_c", "users", NULL);
    GDir *users = g_dir_open(users_dir, 0, NULL);
    if (users != NULL) {
        const char *user = NULL;
        while ((user = g_dir_read_name(users)) != NULL) {
            char *marker = g_build_filename(users_dir, user, "AppData", "Local",
                                            "Activision", "CoD", "__BlackOps", NULL);
            if (g_file_test(marker, G_FILE_TEST_IS_REGULAR)) {
                if (g_unlink(marker) == 0) {
                    zm_log_manager("Removed stale crash marker %s", marker);
                }
            }
            g_free(marker);
        }
        g_dir_close(users);
    }
    g_free(users_dir);
}

/* Shared detached-spawn helper. Children are not reaped by us (we track the
 * game through /proc); GLib's default child handling avoids zombies. */
static gboolean spawn_detached(char **argv, char **env, const char *workdir,
                               GPid *pid_out, GError **error)
{
    GPid pid = 0;
    gboolean ok = g_spawn_async(workdir, argv, env,
                                G_SPAWN_SEARCH_PATH |
                                    G_SPAWN_STDOUT_TO_DEV_NULL |
                                    G_SPAWN_STDERR_TO_DEV_NULL,
                                NULL, NULL, &pid, error);
    if (ok && pid_out != NULL) {
        *pid_out = pid;
    }
    return ok;
}

gboolean zm_launcher_inject(ZmLauncher *launcher, const ZmLaunchOptions *opt, GError **error)
{
    if (opt == NULL) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                    "Missing launch options");
        return FALSE;
    }
    char *injector = opt->injector_path != NULL && *opt->injector_path != '\0'
                         ? zm_paths_expand(opt->injector_path)
                         : zm_paths_find_resource("injector.exe");
    char *dll = opt->dll_path != NULL && *opt->dll_path != '\0'
                    ? zm_paths_expand(opt->dll_path)
                    : zm_paths_find_resource("zombies_modmenu.dll");
    if (!zm_paths_file_exists(injector)) {
        g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_NOENT,
                    "Injector helper not found: %s", injector);
        g_free(injector);
        g_free(dll);
        return FALSE;
    }
    if (!zm_paths_file_exists(dll)) {
        g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_NOENT,
                    "Mod menu DLL not found: %s", dll);
        g_free(injector);
        g_free(dll);
        return FALSE;
    }

    /* Build an options copy that points at the resolved artifacts. */
    ZmLaunchOptions resolved = *opt;
    resolved.injector_path = injector;
    resolved.dll_path = dll;
    resolved.inject_overlay = TRUE;

    char *log_dir = zm_paths_log_dir();
    GError *dir_error = NULL;
    if (!zm_paths_ensure_dir(log_dir, &dir_error)) {
        zm_log_manager("Unable to create log directory %s: %s", log_dir,
                       dir_error != NULL ? dir_error->message : "unknown");
        if (dir_error != NULL) {
            g_error_free(dir_error);
        }
    }
    g_free(log_dir);

    char **argv = zm_launch_build_injector_argv(&resolved);
    char **env = zm_launch_build_env(&resolved);
    char *workdir = opt->game_dir != NULL && *opt->game_dir != '\0'
                        ? zm_paths_expand(opt->game_dir)
                        : zm_paths_default_game_dir();

    GPid pid = 0;
    gboolean ok = spawn_detached(argv, env, workdir, &pid, error);
    if (ok) {
        if (launcher != NULL) {
            launcher->injector_spawned = TRUE;
            launcher->injector_pid = pid;
        }
        set_message(launcher, "Injector started; waiting for BlackOps.exe window...");
    } else {
        set_message(launcher, "Failed to start injector helper");
    }

    g_strfreev(argv);
    g_strfreev(env);
    g_free(workdir);
    g_free(injector);
    g_free(dll);
    return ok;
}

gboolean zm_launcher_start(ZmLauncher *launcher, const ZmLaunchOptions *opt, GError **error)
{
    if (opt == NULL) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                    "Missing launch options");
        return FALSE;
    }
    char *game_dir = opt->game_dir != NULL && *opt->game_dir != '\0'
                         ? zm_paths_expand(opt->game_dir)
                         : zm_paths_default_game_dir();
    char *exe_path = g_build_filename(game_dir, "BlackOps.exe", NULL);
    if (!zm_paths_file_exists(exe_path)) {
        g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_NOENT,
                    "BlackOps.exe not found in %s", game_dir);
        g_free(exe_path);
        g_free(game_dir);
        return FALSE;
    }
    g_free(exe_path);

    /* Make sure directories used by the game-side helper exist now, so the
     * overlay's logger never has to create them inside Wine. */
    GError *local_error = NULL;
    char *config_file = opt->config_path != NULL && *opt->config_path != '\0'
                            ? zm_paths_expand(opt->config_path)
                            : zm_paths_config_file();
    char *config_dir = g_path_get_dirname(config_file);
    if (!zm_paths_ensure_dir(config_dir, &local_error)) {
        zm_log_manager("Warning: cannot create config dir %s: %s", config_dir,
                       local_error != NULL ? local_error->message : "unknown");
        if (local_error != NULL) {
            g_error_free(local_error);
            local_error = NULL;
        }
    }
    g_free(config_dir);
    g_free(config_file);

    char *log_dir = zm_paths_log_dir();
    if (!zm_paths_ensure_dir(log_dir, &local_error)) {
        zm_log_manager("Warning: cannot create log dir %s: %s", log_dir,
                       local_error != NULL ? local_error->message : "unknown");
        if (local_error != NULL) {
            g_error_free(local_error);
            local_error = NULL;
        }
    }
    g_free(log_dir);

    /* Toggle monkeytoy in the game config for console support; failure here
     * is non-fatal because we also pass +set monkeytoy 0. */
    if (!zm_launch_set_monkeytoy(game_dir, opt->enable_console, &local_error)) {
        zm_log_manager("Warning: could not update monkeytoy setting: %s",
                       local_error != NULL ? local_error->message : "unknown");
        if (local_error != NULL) {
            g_error_free(local_error);
            local_error = NULL;
        }
    }

    /* Disable Wine-broken depth-of-field/motion blur so aiming down sights
     * does not blur the whole screen. */
    if (!zm_launch_apply_wine_graphics_fixes(game_dir, &local_error)) {
        zm_log_manager("Warning: could not apply graphics compatibility fixes: %s",
                       local_error != NULL ? local_error->message : "unknown");
        if (local_error != NULL) {
            g_error_free(local_error);
            local_error = NULL;
        }
    }

    /* Skip the modal safe-mode prompt caused by an unclean previous exit. */
    char *prefix_clean = opt->wine_prefix != NULL && *opt->wine_prefix != '\0'
                             ? zm_paths_expand(opt->wine_prefix)
                             : zm_paths_default_wine_prefix();
    clear_crash_markers(prefix_clean);
    g_free(prefix_clean);

    char **argv = zm_launch_build_game_argv(opt);
    char **env = zm_launch_build_env(opt);
    GPid pid = 0;
    gboolean ok = spawn_detached(argv, env, game_dir, &pid, error);
    g_strfreev(argv);
    g_strfreev(env);

    if (!ok) {
        set_message(launcher, "Failed to start wine / BlackOps.exe");
        g_free(game_dir);
        return FALSE;
    }

    if (launcher != NULL) {
        launcher->game_spawned = TRUE;
        launcher->game_pid = pid;
    }
    char *msg = opt->map_id != NULL && *opt->map_id != '\0'
                    ? g_strdup_printf("Launching Black Ops directly into %s...", opt->map_id)
                    : g_strdup("Launching Black Ops main menu...");
    set_message(launcher, msg);
    g_free(msg);

    gboolean inject_ok = TRUE;
    if (opt->inject_overlay) {
        GError *inject_error = NULL;
        inject_ok = zm_launcher_inject(launcher, opt, &inject_error);
        if (!inject_ok) {
            /* The game is already starting; report the injection failure to
             * the UI but leave the game running. Propagate the error so the
             * caller can surface it while still knowing the game launched. */
            if (error != NULL && *error == NULL) {
                g_propagate_error(error, inject_error);
            } else if (inject_error != NULL) {
                g_error_free(inject_error);
            }
            set_message(launcher, "Game started, but injector could not be launched");
        }
    }

    g_free(game_dir);
    return inject_ok;
}

pid_t zm_launcher_game_pid(void)
{
    pid_t pid = 0;
    if (zm_process_find_pid("BlackOps.exe", &pid)) {
        return pid;
    }
    return 0;
}

char *zm_launcher_read_injector_status(void)
{
    char *path = zm_paths_injector_log_file();
    char *contents = NULL;
    gsize length = 0;
    if (!g_file_get_contents(path, &contents, &length, NULL)) {
        g_free(path);
        return NULL;
    }
    g_free(path);

    /* Return the last non-empty trimmed line. */
    char **lines = g_strsplit(contents, "\n", -1);
    char *last = NULL;
    for (int i = 0; lines != NULL && lines[i] != NULL; ++i) {
        g_strstrip(lines[i]);
        if (lines[i][0] != '\0') {
            g_free(last);
            last = g_strdup(lines[i]);
        }
    }
    g_strfreev(lines);
    g_free(contents);
    return last;
}
