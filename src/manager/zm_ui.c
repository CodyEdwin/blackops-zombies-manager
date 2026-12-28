/*
 * zm_ui.c - Window shell, navigation, status bar and launch orchestration for
 *           the GTK 3 Zombies Manager.
 */
#include "zm_ui_private.h"
#include "zm_paths.h"
#include "zm_process.h"

#include <string.h>

/* ------------------------------------------------------------------------- */
/* Status helpers                                                            */
/* ------------------------------------------------------------------------- */

void zm_ui_set_status(ZmUi *ui, const char *text, gboolean is_error)
{
    if (ui == NULL || ui->status_text == NULL) {
        return;
    }
    gtk_label_set_text(GTK_LABEL(ui->status_text), text != NULL ? text : "");
    GtkStyleContext *ctx = gtk_widget_get_style_context(ui->status_text);
    gtk_style_context_remove_class(ctx, "status-text-error");
    gtk_style_context_remove_class(ctx, "status-text-ok");
    if (is_error) {
        gtk_style_context_add_class(ctx, "status-text-error");
    } else if (text != NULL && *text != '\0') {
        gtk_style_context_add_class(ctx, "status-text-ok");
    }
}

void zm_ui_error_dialog(ZmUi *ui, const char *primary, const char *secondary)
{
    if (ui == NULL || ui->window == NULL) {
        zm_log_manager("ERROR: %s (%s)", primary != NULL ? primary : "",
                       secondary != NULL ? secondary : "");
        return;
    }
    GtkWidget *dialog = gtk_message_dialog_new(
        GTK_WINDOW(ui->window),
        GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        GTK_MESSAGE_ERROR, GTK_BUTTONS_OK, "%s",
        primary != NULL ? primary : "Error");
    gtk_window_set_title(GTK_WINDOW(dialog), "Black Ops Zombies Manager");
    if (secondary != NULL && *secondary != '\0') {
        gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog),
                                                 "%s", secondary);
    }
    gtk_dialog_run(GTK_DIALOG(dialog));
    gtk_widget_destroy(dialog);
}

gboolean zm_ui_save_config(ZmUi *ui)
{
    if (ui == NULL || ui->config == NULL) {
        return FALSE;
    }
    GError *error = NULL;
    if (!zm_config_save(ui->config, ui->config_path, &error)) {
        char *msg = g_strdup_printf("Could not save configuration: %s",
                                    error != NULL ? error->message : "unknown error");
        zm_log_manager("%s", msg);
        zm_ui_set_status(ui, msg, TRUE);
        if (ui->window != NULL) {
            zm_ui_error_dialog(ui, "Could not save configuration",
                               error != NULL ? error->message : NULL);
        }
        g_free(msg);
        if (error != NULL) {
            g_error_free(error);
        }
        return FALSE;
    }
    return TRUE;
}

/* ------------------------------------------------------------------------- */
/* Runtime status polling                                                    */
/* ------------------------------------------------------------------------- */

static void fill_launch_options(ZmUi *ui, ZmLaunchOptions *opt,
                                const char *map_id, gboolean inject_only)
{
    memset(opt, 0, sizeof(*opt));
    opt->game_dir = ui->config->game_dir;
    opt->wine_prefix = ui->config->wine_prefix;
    opt->wine_binary = ui->config->wine_binary;
    opt->map_id = map_id;
    opt->injector_path = ui->injector_path;
    opt->dll_path = ui->dll_path;
    opt->config_path = ui->config_path;
    opt->mod_log_path = ui->mod_log_path;
    opt->injector_log_path = ui->injector_log_path;
    opt->fullscreen = ui->config->fullscreen;
    opt->enable_console = ui->config->enable_console;
    opt->inject_overlay = inject_only ? TRUE : ui->config->inject_overlay;
    opt->wait_seconds = 60;
}

void zm_ui_refresh_runtime(ZmUi *ui)
{
    if (ui == NULL) {
        return;
    }
    pid_t pid = zm_launcher_game_pid();

    if (ui->status_pill != NULL) {
        GtkStyleContext *ctx = gtk_widget_get_style_context(ui->status_pill);
        gtk_style_context_remove_class(ctx, "status-pill-offline");
        gtk_style_context_remove_class(ctx, "status-pill-running");
        gtk_style_context_remove_class(ctx, "status-pill-busy");
        if (ui->busy) {
            gtk_style_context_add_class(ctx, "status-pill-busy");
            gtk_label_set_text(GTK_LABEL(ui->status_pill_label), "●  LAUNCHING");
        } else if (pid > 0) {
            gtk_style_context_add_class(ctx, "status-pill-running");
            gtk_label_set_text(GTK_LABEL(ui->status_pill_label), "●  GAME RUNNING");
        } else {
            gtk_style_context_add_class(ctx, "status-pill-offline");
            gtk_label_set_text(GTK_LABEL(ui->status_pill_label), "●  GAME OFFLINE");
        }
    }
    if (ui->pid_label != NULL) {
        if (pid > 0) {
            char buf[64];
            g_snprintf(buf, sizeof(buf), "BlackOps.exe · PID %d", (int)pid);
            gtk_label_set_text(GTK_LABEL(ui->pid_label), buf);
        } else {
            gtk_label_set_text(GTK_LABEL(ui->pid_label), "No Black Ops process detected");
        }
    }
    if (ui->injector_status_label != NULL) {
        char *line = zm_launcher_read_injector_status();
        if (line != NULL && *line != '\0') {
            char *text = g_strdup_printf("Injector log: %s", line);
            gtk_label_set_text(GTK_LABEL(ui->injector_status_label), text);
            g_free(text);
        } else {
            gtk_label_set_text(GTK_LABEL(ui->injector_status_label),
                               "Injector log: no injections yet");
        }
        g_free(line);
    }
    if (ui->overlay_status_label != NULL) {
        char *text = g_strdup_printf("Overlay log: %s", ui->mod_log_path);
        gtk_label_set_text(GTK_LABEL(ui->overlay_status_label), text);
        g_free(text);
    }
    if (ui->spinner != NULL) {
        if (ui->busy) {
            gtk_widget_show(ui->spinner);
            gtk_spinner_start(GTK_SPINNER(ui->spinner));
        } else {
            gtk_spinner_stop(GTK_SPINNER(ui->spinner));
            gtk_widget_hide(ui->spinner);
        }
    }
}

/* ------------------------------------------------------------------------- */
/* Launch actions                                                            */
/* ------------------------------------------------------------------------- */

static void launch_internal(ZmUi *ui, const char *map_id, gboolean menu)
{
    if (ui == NULL || ui->busy) {
        return;
    }
    pid_t running = zm_launcher_game_pid();
    if (running > 0) {
        char *detail = g_strdup_printf(
            "Black Ops is already running (PID %d). Close it first, or use "
            "\"Inject into running game\" to load the mod menu into the existing process.",
            (int)running);
        zm_ui_error_dialog(ui, "Black Ops is already running", detail);
        zm_ui_set_status(ui, "Launch skipped: Black Ops is already running.", TRUE);
        g_free(detail);
        return;
    }

    const ZmMapInfo *map = NULL;
    if (!menu) {
        map = zm_maps_find(ui->maps, map_id);
        if (map == NULL) {
            zm_ui_error_dialog(ui, "Unknown map", "The selected map is not in the registry.");
            zm_ui_set_status(ui, "Launch failed: unknown map.", TRUE);
            return;
        }
        if (!map->installed) {
            char *detail = g_strdup_printf("%s is not installed (missing zone/Common/%s).",
                                           map->title, map->zone_file);
            zm_ui_error_dialog(ui, "Map not installed", detail);
            zm_ui_set_status(ui, "Launch failed: map files are not installed.", TRUE);
            g_free(detail);
            return;
        }
    }

    if (!zm_ui_save_config(ui)) {
        return;
    }

    ZmLaunchOptions opt;
    fill_launch_options(ui, &opt, menu ? NULL : map_id, FALSE);

    ui->busy = TRUE;
    zm_ui_refresh_runtime(ui);
    char *starting = menu ? g_strdup("Launching Call of Duty: Black Ops main menu...")
                          : g_strdup_printf("Launching %s...", map != NULL ? map->title : map_id);
    zm_ui_set_status(ui, starting, FALSE);
    g_free(starting);

    GError *error = NULL;
    gboolean ok = zm_launcher_start(&ui->launcher, &opt, &error);
    ui->busy = FALSE;

    if (!ok && error != NULL) {
        gboolean game_started = ui->launcher.game_spawned;
        zm_ui_error_dialog(ui,
                           game_started ? "Game started, but overlay injector failed"
                                        : "Could not launch Black Ops",
                           error->message);
        zm_ui_set_status(ui, error->message, TRUE);
        zm_log_manager("Launch issue: %s", error->message);
        g_error_free(error);
    } else if (ok) {
        if (!menu && map_id != NULL) {
            g_free(ui->config->last_map);
            ui->config->last_map = g_strdup(map_id);
            g_free(ui->selected_map);
            ui->selected_map = g_strdup(map_id);
            zm_ui_save_config(ui);
        }
        if (menu) {
            zm_ui_set_status(ui, "Black Ops main menu is starting.", FALSE);
        } else {
            char *launch_msg = g_strdup_printf(
                "Black Ops is starting directly into the map. Press %s in-game for the mod menu.",
                zm_config_get_hotkey(ui->config, ZM_ACTION_TOGGLE_MENU));
            zm_ui_set_status(ui, launch_msg, FALSE);
            g_free(launch_msg);
        }
        zm_log_manager("Launched %s (inject=%s)", menu ? "main menu" : map_id,
                       opt.inject_overlay ? "yes" : "no");
        zm_ui_refresh_maps(ui);
    }

    zm_ui_refresh_runtime(ui);
}

void zm_ui_launch_map(ZmUi *ui, const char *map_id)
{
    launch_internal(ui, map_id, FALSE);
}

void zm_ui_launch_menu(ZmUi *ui)
{
    launch_internal(ui, NULL, TRUE);
}

void zm_ui_inject_running(ZmUi *ui)
{
    if (ui == NULL || ui->busy) {
        return;
    }
    pid_t pid = zm_launcher_game_pid();
    if (pid <= 0) {
        zm_ui_error_dialog(ui, "Black Ops is not running",
                           "Start the game first (from a map or the main menu), then inject the overlay.");
        zm_ui_set_status(ui, "Inject skipped: Black Ops is not running.", TRUE);
        return;
    }
    ZmLaunchOptions opt;
    fill_launch_options(ui, &opt, NULL, TRUE);
    GError *error = NULL;
    if (!zm_launcher_inject(&ui->launcher, &opt, &error)) {
        zm_ui_error_dialog(ui, "Could not start the injector",
                           error != NULL ? error->message : NULL);
        zm_ui_set_status(ui, error != NULL ? error->message : "Injector failed.", TRUE);
        zm_log_manager("Injector failed: %s",
                       error != NULL ? error->message : "unknown error");
        if (error != NULL) {
            g_error_free(error);
        }
    } else {
        char *msg = g_strdup_printf(
            "Injector started for running Black Ops (PID %d). Overlay will appear when the next frame renders.",
            (int)pid);
        zm_ui_set_status(ui, msg, FALSE);
        zm_log_manager("%s", msg);
        g_free(msg);
    }
    zm_ui_refresh_runtime(ui);
}

void zm_ui_refresh_maps(ZmUi *ui)
{
    if (ui == NULL) {
        return;
    }
    zm_maps_scan(ui->maps, ui->config->game_dir);
    zm_ui_maps_rebuild(ui);
}

void zm_ui_refresh_hotkeys(ZmUi *ui)
{
    if (ui == NULL) {
        return;
    }
    zm_ui_hotkeys_rebuild(ui);
}

void zm_ui_refresh_settings(ZmUi *ui)
{
    if (ui == NULL) {
        return;
    }
    zm_ui_settings_refresh(ui);
}

/* ------------------------------------------------------------------------- */
/* Window shell construction                                                 */
/* ------------------------------------------------------------------------- */

static void on_window_destroy(GtkWidget *widget, ZmUi *ui)
{
    (void)widget;
    if (ui == NULL) {
        return;
    }
    if (ui->timer_id != 0) {
        g_source_remove(ui->timer_id);
        ui->timer_id = 0;
    }
    ui->window = NULL;
}

static gboolean on_tick(gpointer data)
{
    ZmUi *ui = data;
    if (ui == NULL || ui->window == NULL) {
        if (ui != NULL) {
            ui->timer_id = 0;
        }
        return G_SOURCE_REMOVE;
    }
    zm_ui_refresh_runtime(ui);
    return G_SOURCE_CONTINUE;
}

static void on_nav_clicked(GtkButton *button, ZmUi *ui)
{
    const char *page = g_object_get_data(G_OBJECT(button), "zm-page");
    if (page == NULL || ui->stack == NULL) {
        return;
    }
    gtk_stack_set_visible_child_name(GTK_STACK(ui->stack), page);
    for (int i = 0; i < 4; ++i) {
        GtkWidget *w = ui->nav_buttons[i];
        if (w == NULL) {
            continue;
        }
        GtkStyleContext *ctx = gtk_widget_get_style_context(w);
        if (GTK_WIDGET(button) == w) {
            gtk_style_context_add_class(ctx, "active");
        } else {
            gtk_style_context_remove_class(ctx, "active");
        }
    }
}

static GtkWidget *build_topbar(ZmUi *ui)
{
    GtkWidget *bar = zm_ui_box_new(GTK_ORIENTATION_HORIZONTAL, 14, "topbar");

    GtkWidget *icon = zm_ui_icon_new(46);
    gtk_widget_set_valign(icon, GTK_ALIGN_CENTER);
    gtk_widget_set_halign(icon, GTK_ALIGN_CENTER);
    zm_ui_add_class(icon, "app-logo");
    gtk_box_pack_start(GTK_BOX(bar), icon, FALSE, FALSE, 0);

    GtkWidget *titles = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
    GtkWidget *title = zm_ui_label_new("ZOMBIES MANAGER", "app-title");
    GtkWidget *subtitle = zm_ui_label_new("CALL OF DUTY: BLACK OPS  ·  WINE EDITION", "app-subtitle");
    gtk_box_pack_start(GTK_BOX(titles), title, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(titles), subtitle, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), titles, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(bar), gtk_label_new(""), TRUE, TRUE, 0);

    GtkWidget *version = gtk_label_new("v" ZM_VERSION);
    zm_ui_add_class(version, "version-chip");
    gtk_widget_set_valign(version, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(bar), version, FALSE, FALSE, 0);

    GtkWidget *right = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_valign(right, GTK_ALIGN_CENTER);

    GtkWidget *pill = gtk_label_new("●  GAME OFFLINE");
    zm_ui_add_class(pill, "status-pill");
    zm_ui_add_class(pill, "status-pill-offline");
    gtk_widget_set_halign(pill, GTK_ALIGN_END);
    ui->status_pill = pill;
    ui->status_pill_label = pill;

    GtkWidget *pid = gtk_label_new("No Black Ops process detected");
    zm_ui_add_class(pid, "tiny");
    gtk_widget_set_halign(pid, GTK_ALIGN_END);
    ui->pid_label = pid;

    gtk_box_pack_start(GTK_BOX(right), pill, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(right), pid, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), right, FALSE, FALSE, 0);

    return bar;
}

static GtkWidget *build_sidebar(ZmUi *ui)
{
    GtkWidget *side = zm_ui_box_new(GTK_ORIENTATION_VERTICAL, 5, "sidebar");
    gtk_widget_set_size_request(side, 212, -1);

    GtkWidget *section = zm_ui_label_new("WORKSPACE", "nav-section");
    gtk_box_pack_start(GTK_BOX(side), section, FALSE, FALSE, 0);

    static const char *pages[4] = { "play", "hotkeys", "settings", "about" };
    static char page_storage[4][16] = { "play", "hotkeys", "settings", "about" };
    static const char *labels[4] = {
        "▶   Play Zombies",
        "⌨   Hotkeys",
        "⚙   Settings",
        "ⓘ   About"
    };
    for (int i = 0; i < 4; ++i) {
        ui->nav_pages[i] = pages[i];
        GtkWidget *btn = gtk_button_new_with_label(labels[i]);
        zm_ui_add_class(btn, "nav-button");
        gtk_widget_set_halign(btn, GTK_ALIGN_FILL);
        g_object_set_data(G_OBJECT(btn), "zm-page", page_storage[i]);
        g_signal_connect(btn, "clicked", G_CALLBACK(on_nav_clicked), ui);
        gtk_box_pack_start(GTK_BOX(side), btn, FALSE, FALSE, 0);
        ui->nav_buttons[i] = btn;
    }

    /* Flexible spacer pushes the tip card to the bottom of the sidebar. */
    gtk_box_pack_start(GTK_BOX(side), gtk_label_new(""), TRUE, TRUE, 0);

    GtkWidget *tip = zm_ui_box_new(GTK_ORIENTATION_VERTICAL, 4, "panel-quiet");
    GtkWidget *tip_title = zm_ui_label_new("IN-GAME MENU", "section-title");
    char *tip_text = g_strdup_printf(
        "Press %s while the game window is focused to open the mod menu. "
        "Hotkeys and overlay scale live in Settings and the in-game tabs.",
        zm_config_get_hotkey(ui->config, ZM_ACTION_TOGGLE_MENU));
    GtkWidget *tip_body = zm_ui_label_new(tip_text, "tiny");
    g_free(tip_text);
    gtk_label_set_line_wrap(GTK_LABEL(tip_body), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(tip_body), 24);
    gtk_box_pack_start(GTK_BOX(tip), tip_title, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tip), tip_body, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(side), tip, FALSE, FALSE, 0);

    return side;
}

static GtkWidget *build_statusbar(ZmUi *ui)
{
    GtkWidget *bar = zm_ui_box_new(GTK_ORIENTATION_HORIZONTAL, 10, "status-bar");

    GtkWidget *spinner = gtk_spinner_new();
    gtk_widget_set_size_request(spinner, 14, 14);
    gtk_widget_set_valign(spinner, GTK_ALIGN_CENTER);
    gtk_widget_set_no_show_all(spinner, TRUE);
    gtk_widget_hide(spinner);
    ui->spinner = spinner;
    gtk_box_pack_start(GTK_BOX(bar), spinner, FALSE, FALSE, 0);

    GtkWidget *status = zm_ui_label_new("Ready. Choose a map to launch solo Zombies.", "status-text");
    gtk_label_set_ellipsize(GTK_LABEL(status), PANGO_ELLIPSIZE_END);
    gtk_widget_set_hexpand(status, TRUE);
    ui->status_text = status;
    gtk_box_pack_start(GTK_BOX(bar), status, TRUE, TRUE, 0);

    GtkWidget *hint = zm_ui_label_new("Solo / offline  ·  WINEPREFIX overrides managed per launch", "tiny");
    gtk_box_pack_end(GTK_BOX(bar), hint, FALSE, FALSE, 0);

    return bar;
}

static GtkWidget *wrap_page(GtkWidget *page)
{
    GtkWidget *scrolled = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled),
                                   GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_container_add(GTK_CONTAINER(scrolled), page);
    gtk_widget_set_hexpand(scrolled, TRUE);
    gtk_widget_set_vexpand(scrolled, TRUE);
    return scrolled;
}

static GtkWidget *build_window(ZmUi *ui)
{
    GtkWidget *window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(window), ZM_APP_NAME);
    gtk_window_set_default_size(GTK_WINDOW(window), 1160, 790);
    gtk_widget_set_size_request(window, 940, 640);
    gtk_window_set_position(GTK_WINDOW(window), GTK_WIN_POS_CENTER);
    zm_ui_add_class(window, "app-root");

    char *icon_path = zm_paths_find_resource("blackops-zombies-manager.svg");
    if (icon_path != NULL && zm_paths_file_exists(icon_path)) {
        GError *icon_error = NULL;
        if (!gtk_window_set_icon_from_file(GTK_WINDOW(window), icon_path, &icon_error)) {
            if (icon_error != NULL) {
                g_error_free(icon_error);
            }
        }
    }
    g_free(icon_path);
    ui->window = window;

    GtkWidget *root = zm_ui_box_new(GTK_ORIENTATION_VERTICAL, 0, "app-root");
    gtk_container_add(GTK_CONTAINER(window), root);

    gtk_box_pack_start(GTK_BOX(root), build_topbar(ui), FALSE, FALSE, 0);

    GtkWidget *body = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_vexpand(body, TRUE);
    gtk_box_pack_start(GTK_BOX(root), body, TRUE, TRUE, 0);

    gtk_box_pack_start(GTK_BOX(body), build_sidebar(ui), FALSE, FALSE, 0);

    GtkWidget *stack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(stack), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    gtk_stack_set_transition_duration(GTK_STACK(stack), 140);
    gtk_widget_set_hexpand(stack, TRUE);
    gtk_widget_set_vexpand(stack, TRUE);
    ui->stack = stack;

    gtk_stack_add_named(GTK_STACK(stack), wrap_page(zm_ui_page_maps_new(ui)), "play");
    gtk_stack_add_named(GTK_STACK(stack), wrap_page(zm_ui_page_hotkeys_new(ui)), "hotkeys");
    gtk_stack_add_named(GTK_STACK(stack), wrap_page(zm_ui_page_settings_new(ui)), "settings");
    gtk_stack_add_named(GTK_STACK(stack), wrap_page(zm_ui_page_about_new(ui)), "about");

    gtk_box_pack_start(GTK_BOX(body), stack, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(root), build_statusbar(ui), FALSE, FALSE, 0);

    /* Start on the Play page. */
    gtk_stack_set_visible_child_name(GTK_STACK(stack), "play");
    if (ui->nav_buttons[0] != NULL) {
        GtkStyleContext *ctx = gtk_widget_get_style_context(ui->nav_buttons[0]);
        gtk_style_context_add_class(ctx, "active");
    }

    return window;
}

/* ------------------------------------------------------------------------- */
/* Public lifecycle                                                          */
/* ------------------------------------------------------------------------- */

ZmUi *zm_ui_create(ZmConfig *config, const char *config_path)
{
    ZmUi *ui = g_new0(ZmUi, 1);
    ui->config = config;
    if (config_path != NULL && *config_path != '\0') {
        ui->config_path = g_strdup(config_path);
    } else {
        ui->config_path = zm_paths_config_file();
    }
    ui->maps = zm_maps_new();
    zm_launcher_init(&ui->launcher);
    ui->injector_path = zm_paths_find_resource("injector.exe");
    ui->dll_path = zm_paths_find_resource("zombies_modmenu.dll");
    ui->mod_log_path = zm_paths_mod_log_file();
    ui->injector_log_path = zm_paths_injector_log_file();
    ui->selected_map = ui->config->last_map != NULL
                           ? g_strdup(ui->config->last_map)
                           : g_strdup(ZM_DEFAULT_MAP_ID);

    zm_ui_theme_apply();
    zm_maps_scan(ui->maps, ui->config->game_dir);

    GtkWidget *window = build_window(ui);
    gtk_widget_show_all(window);
    if (ui->spinner != NULL) {
        gtk_widget_hide(ui->spinner);
    }
    g_signal_connect(window, "destroy", G_CALLBACK(on_window_destroy), ui);

    zm_ui_refresh_maps(ui);
    zm_ui_refresh_hotkeys(ui);
    zm_ui_refresh_settings(ui);
    zm_ui_refresh_runtime(ui);

    ui->timer_id = g_timeout_add_seconds(1, on_tick, ui);
    return ui;
}

void zm_ui_show(ZmUi *ui)
{
    if (ui != NULL && ui->window != NULL) {
        gtk_window_present(GTK_WINDOW(ui->window));
    }
}

void zm_ui_free(ZmUi *ui)
{
    if (ui == NULL) {
        return;
    }
    if (ui->timer_id != 0) {
        g_source_remove(ui->timer_id);
        ui->timer_id = 0;
    }
    zm_launcher_clear(&ui->launcher);
    zm_maps_free(ui->maps);
    zm_config_free(ui->config);
    g_free(ui->config_path);
    g_free(ui->selected_map);
    g_free(ui->injector_path);
    g_free(ui->dll_path);
    g_free(ui->mod_log_path);
    g_free(ui->injector_log_path);
    g_free(ui);
}
