/*
 * main.c - Entry point and CLI for the Black Ops Zombies Manager.
 *
 * GUI mode starts the GTK 3 interface. Headless modes support scripting and
 * verification:
 *   --version          print version
 *   --list-maps        print known maps and installation state
 *   --print-command    print the shell-quoted Wine launch command
 *   --no-gui           launch game/injector and exit
 *   --map <id>         direct map id (or pass it as a positional argument)
 *   --menu             boot to the main menu instead of a map
 *   --no-overlay       skip the overlay injector for this run
 *   --config <path>    override config.ini
 *   --game-dir <path>  override game directory for this run
 *   --wine-prefix <p>  override Wine prefix for this run
 */
#include <gtk/gtk.h>
#include <stdio.h>
#include <string.h>

#include "zm_actions.h"
#include "zm_config.h"
#include "zm_launch.h"
#include "zm_launcher.h"
#include "zm_maps.h"
#include "zm_paths.h"
#include "zm_ui.h"

typedef struct CliOptions {
    gboolean version;
    gboolean list_maps;
    gboolean print_command;
    gboolean no_gui;
    gboolean menu;
    gboolean no_overlay;
    char    *map;
    char    *config;
    char    *game_dir;
    char    *wine_prefix;
    char    *wine_binary;
    char   **remaining;
} CliOptions;

static void apply_cli_overrides(CliOptions *opt, ZmConfig *cfg)
{
    if (opt->game_dir != NULL && *opt->game_dir != '\0') {
        g_free(cfg->game_dir);
        cfg->game_dir = zm_paths_expand(opt->game_dir);
    }
    if (opt->wine_prefix != NULL && *opt->wine_prefix != '\0') {
        g_free(cfg->wine_prefix);
        cfg->wine_prefix = zm_paths_expand(opt->wine_prefix);
    }
    if (opt->wine_binary != NULL && *opt->wine_binary != '\0') {
        g_free(cfg->wine_binary);
        cfg->wine_binary = g_strdup(opt->wine_binary);
    }
    if (opt->no_overlay) {
        cfg->inject_overlay = FALSE;
    }
}

/* Choose the map for CLI launch/print. Returns a newly allocated id, or NULL
 * for booting to the main menu. */
static char *resolve_cli_map(CliOptions *opt, const ZmConfig *cfg, GError **error)
{
    if (opt->menu) {
        if (opt->map != NULL || (opt->remaining != NULL && opt->remaining[0] != NULL)) {
            g_set_error(error, G_OPTION_ERROR, G_OPTION_ERROR_BAD_VALUE,
                        "--menu cannot be combined with a map id");
            return NULL;
        }
        return NULL;
    }
    const char *id = NULL;
    if (opt->map != NULL && *opt->map != '\0') {
        id = opt->map;
    } else if (opt->remaining != NULL && opt->remaining[0] != NULL && *opt->remaining[0] != '\0') {
        id = opt->remaining[0];
    } else if (cfg->last_map != NULL && *cfg->last_map != '\0') {
        id = cfg->last_map;
    } else {
        id = ZM_DEFAULT_MAP_ID;
    }
    return g_strdup(id);
}

static void fill_options_from_config(const ZmConfig *cfg, const char *config_path,
                                     const char *map_id, ZmLaunchOptions *lo)
{
    memset(lo, 0, sizeof(*lo));
    lo->game_dir = cfg->game_dir;
    lo->wine_prefix = cfg->wine_prefix;
    lo->wine_binary = cfg->wine_binary;
    lo->map_id = map_id;
    lo->injector_path = NULL; /* resolved below */
    lo->dll_path = NULL;
    lo->config_path = config_path;
    lo->mod_log_path = NULL;
    lo->injector_log_path = NULL;
    lo->fullscreen = cfg->fullscreen;
    lo->enable_console = cfg->enable_console;
    lo->inject_overlay = cfg->inject_overlay;
    lo->wait_seconds = 60;

    /* Resolve companion artifacts and log paths. Stored in static
     * option-owned strings for the lifetime of this process. */
    static char *injector;
    static char *dll;
    static char *mod_log;
    static char *inj_log;
    g_free(injector);
    g_free(dll);
    g_free(mod_log);
    g_free(inj_log);
    injector = zm_paths_find_resource("injector.exe");
    dll = zm_paths_find_resource("zombies_modmenu.dll");
    mod_log = zm_paths_mod_log_file();
    inj_log = zm_paths_injector_log_file();
    lo->injector_path = injector;
    lo->dll_path = dll;
    lo->mod_log_path = mod_log;
    lo->injector_log_path = inj_log;
}

static int handle_list_maps(CliOptions *opt, ZmConfig *cfg)
{
    (void)opt;
    ZmMapRegistry *reg = zm_maps_new();
    zm_maps_scan(reg, cfg->game_dir);
    for (guint i = 0; i < zm_maps_count(reg); ++i) {
        const ZmMapInfo *m = zm_maps_at(reg, i);
        g_print("%s|%s|%s|%s|%s\n", m->id, m->title, m->pack,
                m->installed ? "installed" : "missing",
                m->dlc ? "dlc" : "base");
    }
    zm_maps_free(reg);
    return 0;
}

static int handle_print_command(CliOptions *opt, ZmConfig *cfg, const char *config_path)
{
    GError *error = NULL;
    char *map_id = resolve_cli_map(opt, cfg, &error);
    if (error != NULL) {
        g_printerr("Error: %s\n", error->message);
        g_error_free(error);
        return 2;
    }
    ZmLaunchOptions lo;
    fill_options_from_config(cfg, config_path, map_id, &lo);
    char *text = zm_launch_print_command(&lo);
    g_print("%s", text);
    g_free(text);
    g_free(map_id);
    return 0;
}

static int handle_nogui_launch(CliOptions *opt, ZmConfig *cfg, const char *config_path)
{
    GError *error = NULL;
    char *map_id = resolve_cli_map(opt, cfg, &error);
    if (error != NULL) {
        g_printerr("Error: %s\n", error->message);
        g_error_free(error);
        return 2;
    }

    if (map_id != NULL) {
        ZmMapRegistry *reg = zm_maps_new();
        zm_maps_scan(reg, cfg->game_dir);
        const ZmMapInfo *m = zm_maps_find(reg, map_id);
        if (m == NULL) {
            g_printerr("Error: unknown map id '%s'. Use --list-maps to see available maps.\n", map_id);
            zm_maps_free(reg);
            g_free(map_id);
            return 2;
        }
        if (!m->installed) {
            g_printerr("Error: map '%s' is not installed (missing zone/Common/%s).\n",
                       map_id, m->zone_file);
            zm_maps_free(reg);
            g_free(map_id);
            return 2;
        }
        zm_maps_free(reg);
    }

    ZmLaunchOptions lo;
    fill_options_from_config(cfg, config_path, map_id, &lo);
    char *preview = zm_launch_print_command(&lo);
    g_print("%s", preview);
    g_free(preview);

    ZmLauncher launcher;
    zm_launcher_init(&launcher);
    gboolean ok = zm_launcher_start(&launcher, &lo, &error);
    if (error != NULL) {
        g_printerr("Error: %s\n", error->message);
        g_error_free(error);
    }
    if (launcher.last_message != NULL) {
        g_print("%s\n", launcher.last_message);
    }
    zm_launcher_clear(&launcher);
    g_free(map_id);
    return ok ? 0 : 1;
}

int main(int argc, char **argv)
{
    CliOptions opt;
    memset(&opt, 0, sizeof(opt));

    GOptionEntry entries[] = {
        { "version", 0, 0, G_OPTION_ARG_NONE, &opt.version, "Print version and exit", NULL },
        { "list-maps", 0, 0, G_OPTION_ARG_NONE, &opt.list_maps, "List known Zombies maps and exit", NULL },
        { "print-command", 0, 0, G_OPTION_ARG_NONE, &opt.print_command, "Print the Wine launch command and exit", NULL },
        { "no-gui", 0, 0, G_OPTION_ARG_NONE, &opt.no_gui, "Launch directly without starting the GTK UI", NULL },
        { "menu", 0, 0, G_OPTION_ARG_NONE, &opt.menu, "Boot to the main menu instead of a map", NULL },
        { "no-overlay", 0, 0, G_OPTION_ARG_NONE, &opt.no_overlay, "Do not inject the overlay for this run", NULL },
        { "map", 0, 0, G_OPTION_ARG_STRING, &opt.map, "Map id for launch/print (e.g. zombie_theater)", "ID" },
        { "config", 0, 0, G_OPTION_ARG_FILENAME, &opt.config, "Override config.ini path", "PATH" },
        { "game-dir", 0, 0, G_OPTION_ARG_FILENAME, &opt.game_dir, "Override game directory for this run", "PATH" },
        { "wine-prefix", 0, 0, G_OPTION_ARG_FILENAME, &opt.wine_prefix, "Override Wine prefix for this run", "PATH" },
        { "wine-binary", 0, 0, G_OPTION_ARG_FILENAME, &opt.wine_binary, "Override Wine executable for this run", "PATH" },
        { G_OPTION_REMAINING, 0, 0, G_OPTION_ARG_STRING_ARRAY, &opt.remaining, NULL, "MAP_ID" },
        { NULL, 0, 0, 0, NULL, NULL, NULL }
    };

    GOptionContext *context = g_option_context_new("- Call of Duty: Black Ops Zombies launcher & mod menu");
    g_option_context_set_summary(context,
        "Native GTK 3 launcher and in-game mod menu for solo Black Ops Zombies under Wine.\n"
        "With no options, opens the GUI. Use --no-gui --map <id> for scripted launches.");
    g_option_context_add_main_entries(context, entries, NULL);
    GError *error = NULL;
    if (!g_option_context_parse(context, &argc, &argv, &error)) {
        g_printerr("Option error: %s\n", error->message);
        g_error_free(error);
        g_option_context_free(context);
        return 2;
    }
    g_option_context_free(context);

    if (opt.version) {
        g_print("%s v%s\n", ZM_APP_NAME, ZM_VERSION);
        return 0;
    }

    char *config_path = opt.config != NULL && *opt.config != '\0'
                            ? zm_paths_expand(opt.config)
                            : zm_paths_config_file();

    ZmConfig *cfg = zm_config_new();
    if (!zm_config_load(cfg, config_path, &error)) {
        g_printerr("Error: could not load config %s: %s\n", config_path,
                   error != NULL ? error->message : "unknown error");
        if (error != NULL) {
            g_error_free(error);
        }
        zm_config_free(cfg);
        g_free(config_path);
        return 1;
    }
    apply_cli_overrides(&opt, cfg);

    int exit_code = 0;
    if (opt.list_maps) {
        exit_code = handle_list_maps(&opt, cfg);
    } else if (opt.print_command) {
        exit_code = handle_print_command(&opt, cfg, config_path);
    } else if (opt.no_gui) {
        exit_code = handle_nogui_launch(&opt, cfg, config_path);
    } else {
        /* GTK must not parse our remaining positional argument, so pass a
         * minimal dummy argv. */
        int gtk_argc = 1;
        char *gtk_argv_data[] = { (char *)"zombies-manager", NULL };
        char **gtk_argv = gtk_argv_data;
        if (!gtk_init_check(&gtk_argc, &gtk_argv)) {
            g_printerr("Error: unable to open an X11 display for the GUI. "
                       "Use --no-gui or check DISPLAY.\n");
            zm_config_free(cfg);
            g_free(config_path);
            return 1;
        }
        g_set_prgname("zombies-manager");
        g_set_application_name(ZM_APP_NAME);

        ZmUi *ui = zm_ui_create(cfg, config_path);
        zm_ui_show(ui);
        gtk_main();
        zm_ui_free(ui);
        cfg = NULL; /* owned and freed by UI */
    }

    zm_config_free(cfg);
    g_free(config_path);
    g_strfreev(opt.remaining);
    g_free(opt.map);
    g_free(opt.config);
    g_free(opt.game_dir);
    g_free(opt.wine_prefix);
    g_free(opt.wine_binary);
    return exit_code;
}
