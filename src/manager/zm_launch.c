/*
 * zm_launch.c - Command-line and environment construction for launching
 *               Black Ops under Wine and running the injector helper.
 */
#include "zm_launch.h"
#include "zm_actions.h"
#include "zm_paths.h"

#include <string.h>

/* Append a duplicated string to a GPtrArray. */
static void add_arg(GPtrArray *args, const char *value)
{
    g_ptr_array_add(args, g_strdup(value != NULL ? value : ""));
}

static char **finish_argv(GPtrArray *args)
{
    g_ptr_array_add(args, NULL);
    return (char **)g_ptr_array_free(args, FALSE);
}

/* Resolve an optional path field to a newly allocated Linux path. Caller frees. */
static char *resolve_or_default(const char *value, char *(*default_fn)(void))
{
    if (value != NULL && *value != '\0') {
        return zm_paths_expand(value);
    }
    return default_fn != NULL ? default_fn() : g_strdup("");
}

char **zm_launch_build_game_argv(const ZmLaunchOptions *opt)
{
    GPtrArray *args = g_ptr_array_new();
    const char *wine = (opt != NULL && opt->wine_binary != NULL && *opt->wine_binary != '\0')
                           ? opt->wine_binary
                           : ZM_DEFAULT_WINE_BINARY;

    add_arg(args, wine);
    add_arg(args, "BlackOps.exe");

    /* Fullscreen is explicit so a stale config.cfg cannot fight the option. */
    add_arg(args, "+set");
    add_arg(args, "r_fullscreen");
    add_arg(args, (opt != NULL && opt->fullscreen) ? "1" : "0");

    /* Developer console: BO1 disables the console when monkeytoy=1. Direct
     * map launches also need the console because the overlay starts the map
     * through the game's `map <id>` console command once the frontend is up. */
    if (opt != NULL && (opt->enable_console ||
                        (opt->map_id != NULL && *opt->map_id != '\0'))) {
        add_arg(args, "+set");
        add_arg(args, "monkeytoy");
        add_arg(args, "0");
    }

    /* Map startup is handled by the overlay via ZOMBIES_MANAGER_START_MAP:
     * Black Ops ignores +map/+devmap when the frontend is not ready yet. */
    return finish_argv(args);
}

char **zm_launch_build_injector_argv(const ZmLaunchOptions *opt)
{
    GPtrArray *args = g_ptr_array_new();
    const char *wine = (opt != NULL && opt->wine_binary != NULL && *opt->wine_binary != '\0')
                           ? opt->wine_binary
                           : ZM_DEFAULT_WINE_BINARY;
    char *injector_linux = opt != NULL
                               ? resolve_or_default(opt->injector_path, NULL)
                               : NULL;
    char *dll_linux = opt != NULL ? resolve_or_default(opt->dll_path, NULL) : NULL;
    char *log_linux = opt != NULL
                          ? resolve_or_default(opt->injector_log_path,
                                               zm_paths_injector_log_file)
                          : NULL;

    char *injector_win = zm_paths_to_wine(injector_linux != NULL ? injector_linux : "injector.exe");
    char *dll_win = zm_paths_to_wine(dll_linux != NULL ? dll_linux : "zombies_modmenu.dll");
    char *log_win = zm_paths_to_wine(log_linux != NULL ? log_linux : "");

    int wait = (opt != NULL && opt->wait_seconds > 0) ? opt->wait_seconds : 60;
    char wait_buf[32];
    g_snprintf(wait_buf, sizeof(wait_buf), "%d", wait);

    add_arg(args, wine);
    add_arg(args, injector_win);
    add_arg(args, "--wait");
    add_arg(args, wait_buf);
    add_arg(args, "--process");
    add_arg(args, "BlackOps.exe");
    add_arg(args, "--dll");
    add_arg(args, dll_win);
    add_arg(args, "--log");
    add_arg(args, log_win);

    g_free(injector_linux);
    g_free(dll_linux);
    g_free(log_linux);
    g_free(injector_win);
    g_free(dll_win);
    g_free(log_win);
    return finish_argv(args);
}

char **zm_launch_build_env(const ZmLaunchOptions *opt)
{
    /* Start from the complete parent environment so PATH, DISPLAY, XAUTHORITY,
     * audio and GPU variables keep working, then override our variables. */
    char **env = g_get_environ();

    if (opt == NULL) {
        return env;
    }

    char *prefix = resolve_or_default(opt->wine_prefix, zm_paths_default_wine_prefix);
    char *game = resolve_or_default(opt->game_dir, zm_paths_default_game_dir);
    char *config = resolve_or_default(opt->config_path, zm_paths_config_file);
    char *mod_log = resolve_or_default(opt->mod_log_path, zm_paths_mod_log_file);

    char *config_win = zm_paths_to_wine(config);
    char *mod_log_win = zm_paths_to_wine(mod_log);
    char *game_win = zm_paths_to_wine(game);
    char *prefix_win = zm_paths_to_wine(prefix);

    env = g_environ_setenv(env, "WINEPREFIX", prefix, TRUE);
    env = g_environ_setenv(env, ZM_ENV_CONFIG, config_win, TRUE);
    env = g_environ_setenv(env, ZM_ENV_LOG, mod_log_win, TRUE);
    env = g_environ_setenv(env, ZM_ENV_GAME, game_win, TRUE);
    env = g_environ_setenv(env, ZM_ENV_PREFIX, prefix_win, TRUE);

    /* XACT/XAudio2 compatibility: the game needs the native Microsoft
     * DirectX redistributable DLLs (already placed in system32 by the
     * installer) rather than Wine's partial builtin XACT engine, otherwise
     * weapon/footstep sound effects are silent. Append native,builtin
     * overrides to any existing WINEDLLOVERRIDES value. */
    GString *overrides = g_string_new(NULL);
    const char *existing = g_environ_getenv(env, "WINEDLLOVERRIDES");
    if (existing != NULL && *existing != '\0') {
        g_string_append(overrides, existing);
    }
    char name_buf[48];
    for (int i = 0; i <= 10; ++i) {
        g_snprintf(name_buf, sizeof(name_buf), "xactengine2_%d=n,b;", i);
        g_string_append(overrides, name_buf);
    }
    for (int i = 0; i <= 7; ++i) {
        g_snprintf(name_buf, sizeof(name_buf), "xactengine3_%d=n,b;", i);
        g_string_append(overrides, name_buf);
    }
    for (int i = 0; i <= 9; ++i) {
        g_snprintf(name_buf, sizeof(name_buf), "xaudio2_%d=n,b;", i);
        g_string_append(overrides, name_buf);
    }
    for (int i = 0; i <= 7; ++i) {
        g_snprintf(name_buf, sizeof(name_buf), "x3daudio1_%d=n,b;", i);
        g_string_append(overrides, name_buf);
    }
    for (int i = 0; i <= 5; ++i) {
        g_snprintf(name_buf, sizeof(name_buf), "xapofx1_%d=n,b;", i);
        g_string_append(overrides, name_buf);
    }
    env = g_environ_setenv(env, "WINEDLLOVERRIDES", overrides->str, TRUE);
    g_string_free(overrides, TRUE);

    if (opt->map_id != NULL && *opt->map_id != '\0') {
        /* The overlay consumes these to auto-start the map after the
         * frontend is ready and to force console access for the command. */
        env = g_environ_setenv(env, "ZOMBIES_MANAGER_START_MAP", opt->map_id, TRUE);
        env = g_environ_setenv(env, "ZOMBIES_MANAGER_FORCE_CONSOLE", "1", TRUE);
    } else {
        env = g_environ_unsetenv(env, "ZOMBIES_MANAGER_START_MAP");
        env = g_environ_unsetenv(env, "ZOMBIES_MANAGER_FORCE_CONSOLE");
    }

    g_free(prefix);
    g_free(game);
    g_free(config);
    g_free(mod_log);
    g_free(config_win);
    g_free(mod_log_win);
    g_free(game_win);
    g_free(prefix_win);
    return env;
}

char *zm_launch_shell_quote(const char *arg)
{
    if (arg == NULL || *arg == '\0') {
        return g_strdup("''");
    }
    gboolean safe = TRUE;
    for (const char *p = arg; *p != '\0'; ++p) {
        if (!(g_ascii_isalnum(*p) || strchr("_./:-+,=@%", *p) != NULL)) {
            safe = FALSE;
            break;
        }
    }
    if (safe) {
        return g_strdup(arg);
    }
    GString *out = g_string_new("'");
    for (const char *p = arg; *p != '\0'; ++p) {
        if (*p == '\'') {
            g_string_append(out, "'\"'\"'");
        } else {
            g_string_append_c(out, *p);
        }
    }
    g_string_append_c(out, '\'');
    return g_string_free(out, FALSE);
}

static void append_env_assignment(GString *out, const char *key, const char *value)
{
    char *q = zm_launch_shell_quote(value != NULL ? value : "");
    g_string_append_printf(out, "%s=%s ", key, q);
    g_free(q);
}

char *zm_launch_print_command(const ZmLaunchOptions *opt)
{
    GString *out = g_string_new(NULL);
    char *game = resolve_or_default(opt != NULL ? opt->game_dir : NULL,
                                    zm_paths_default_game_dir);
    char *prefix = resolve_or_default(opt != NULL ? opt->wine_prefix : NULL,
                                      zm_paths_default_wine_prefix);
    char *config = resolve_or_default(opt != NULL ? opt->config_path : NULL,
                                      zm_paths_config_file);
    char *mod_log = resolve_or_default(opt != NULL ? opt->mod_log_path : NULL,
                                       zm_paths_mod_log_file);
    char *game_win = zm_paths_to_wine(game);
    char *config_win = zm_paths_to_wine(config);
    char *mod_log_win = zm_paths_to_wine(mod_log);

    char *game_q = zm_launch_shell_quote(game);
    g_string_append_printf(out, "cd %s && ", game_q);
    g_free(game_q);

    append_env_assignment(out, "WINEPREFIX", prefix);
    append_env_assignment(out, ZM_ENV_CONFIG, config_win);
    append_env_assignment(out, ZM_ENV_LOG, mod_log_win);
    append_env_assignment(out, ZM_ENV_GAME, game_win);
    append_env_assignment(out, ZM_ENV_PREFIX, prefix);
    if (opt != NULL && opt->map_id != NULL && *opt->map_id != '\0') {
        append_env_assignment(out, "ZOMBIES_MANAGER_START_MAP", opt->map_id);
        append_env_assignment(out, "ZOMBIES_MANAGER_FORCE_CONSOLE", "1");
    }

    char **argv = zm_launch_build_game_argv(opt);
    for (int i = 0; argv != NULL && argv[i] != NULL; ++i) {
        char *q = zm_launch_shell_quote(argv[i]);
        if (i > 0) {
            g_string_append_c(out, ' ');
        }
        g_string_append(out, q);
        g_free(q);
    }
    g_strfreev(argv);
    g_string_append_c(out, '\n');

    g_free(game);
    g_free(prefix);
    g_free(config);
    g_free(mod_log);
    g_free(game_win);
    g_free(config_win);
    g_free(mod_log_win);
    return g_string_free(out, FALSE);
}

/* Set a `seta <dvar> "<value>"` line in players/config.cfg, appending it when
 * the dvar is missing. Shared by the Wine graphics/audio compatibility fixes. */
static gboolean set_config_dvar(const char *game_dir, const char *dvar,
                                const char *value, GError **error)
{
    if (game_dir == NULL || *game_dir == '\0' || dvar == NULL || value == NULL) {
        return TRUE;
    }
    char *cfg_path = g_build_filename(game_dir, "players", "config.cfg", NULL);
    if (!g_file_test(cfg_path, G_FILE_TEST_IS_REGULAR)) {
        g_free(cfg_path);
        return TRUE; /* game has not created its config yet */
    }
    char *contents = NULL;
    gsize length = 0;
    if (!g_file_get_contents(cfg_path, &contents, &length, error)) {
        g_free(cfg_path);
        return FALSE;
    }

    char *prefix = g_strdup_printf("seta %s ", dvar);
    char *wanted = g_strdup_printf("seta %s \"%s\"", dvar, value);
    char **lines = g_strsplit(contents, "\n", -1);
    gboolean changed = FALSE;
    gboolean found = FALSE;
    for (int i = 0; lines != NULL && lines[i] != NULL; ++i) {
        if (g_str_has_prefix(lines[i], prefix)) {
            found = TRUE;
            if (g_strcmp0(wanted, lines[i]) != 0) {
                g_free(lines[i]);
                lines[i] = g_strdup(wanted);
                changed = TRUE;
            }
        }
    }
    gboolean ok = TRUE;
    if (!found) {
        /* Append before the con_hidechannel trailer if present, else at end. */
        GString *joined = g_string_new(NULL);
        for (int i = 0; lines != NULL && lines[i] != NULL; ++i) {
            if (lines[i][0] == '\0' && (lines[i + 1] == NULL || lines[i + 2] == NULL)) {
                continue;
            }
            g_string_append(joined, lines[i]);
            g_string_append_c(joined, '\n');
        }
        g_string_append_printf(joined, "%s\n", wanted);
        ok = g_file_set_contents(cfg_path, joined->str, -1, error);
        g_string_free(joined, TRUE);
        changed = TRUE;
    } else if (changed) {
        char *joined = g_strjoinv("\n", lines);
        ok = g_file_set_contents(cfg_path, joined, -1, error);
        g_free(joined);
    }
    g_strfreev(lines);
    g_free(contents);
    g_free(prefix);
    g_free(wanted);
    g_free(cfg_path);
    return ok;
}

gboolean zm_launch_set_monkeytoy(const char *game_dir, gboolean enable, GError **error)
{
    return set_config_dvar(game_dir, "monkeytoy", enable ? "0" : "1", error);
}

gboolean zm_launch_apply_wine_graphics_fixes(const char *game_dir, GError **error)
{
    /* Wine/wined3d renders Black Ops' depth-of-field ADS blur incorrectly,
     * blurring the whole screen. Motion blur is also disabled by default. */
    if (!set_config_dvar(game_dir, "r_dof_enable", "0", error)) {
        return FALSE;
    }
    if (!set_config_dvar(game_dir, "r_blur_allowed", "0", error)) {
        return FALSE;
    }
    if (!set_config_dvar(game_dir, "r_motionblur_enable", "0", error)) {
        return FALSE;
    }
    return TRUE;
}
