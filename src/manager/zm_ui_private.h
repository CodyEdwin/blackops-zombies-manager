/*
 * zm_ui_private.h - Shared state and cross-module prototypes for the GTK UI.
 *
 * The UI is split across small translation units:
 *   zm_ui.c         window shell, header, sidebar, status bar, launch logic
 *   zm_ui_maps.c    Play page (map cards + launch options)
 *   zm_ui_hotkeys.c Hotkeys reference page
 *   zm_ui_settings.c Settings page (paths + overlay preferences)
 *   zm_ui_about.c   About page
 */
#ifndef ZM_UI_PRIVATE_H
#define ZM_UI_PRIVATE_H

#include <gtk/gtk.h>
#include "zm_actions.h"
#include "zm_config.h"
#include "zm_launcher.h"
#include "zm_maps.h"
#include "zm_ui.h"
#include "zm_ui_theme.h"

struct ZmUi {
    /* Window shell */
    GtkWidget *window;
    GtkWidget *stack;
    GtkWidget *nav_buttons[4];
    const char *nav_pages[4];

    /* Header / status bar */
    GtkWidget *status_pill;
    GtkWidget *status_pill_label;
    GtkWidget *pid_label;
    GtkWidget *status_text;
    GtkWidget *spinner;

    /* Play page */
    GtkWidget *maps_list;
    GtkWidget *maps_summary;
    GtkWidget *injector_status_label;
    GtkWidget *overlay_status_label;
    GtkWidget *sw_inject;
    GtkWidget *sw_console;
    GtkWidget *sw_fullscreen;

    /* Hotkeys page */
    GtkWidget *hotkeys_list;

    /* Settings page */
    GtkWidget *settings_game_entry;
    GtkWidget *settings_prefix_entry;
    GtkWidget *settings_wine_entry;
    GtkWidget *settings_scale;
    GtkWidget *settings_opacity;
    GtkWidget *settings_scale_value;
    GtkWidget *settings_opacity_value;
    GtkWidget *sw_show_fps;
    GtkWidget *settings_theme_combo;
    GtkWidget *settings_path_label;

    /* Application state (owned) */
    ZmConfig       *config;
    char           *config_path;
    ZmMapRegistry  *maps;
    ZmLauncher      launcher;
    char           *selected_map;
    char           *injector_path;
    char           *dll_path;
    char           *mod_log_path;
    char           *injector_log_path;
    guint           timer_id;
    gboolean        updating_widgets;
    gboolean        busy;
};

/* Shell helpers (zm_ui.c) */
void      zm_ui_set_status(ZmUi *ui, const char *text, gboolean is_error);
void      zm_ui_error_dialog(ZmUi *ui, const char *primary, const char *secondary);
gboolean  zm_ui_save_config(ZmUi *ui);
void      zm_ui_refresh_maps(ZmUi *ui);
void      zm_ui_refresh_hotkeys(ZmUi *ui);
void      zm_ui_refresh_settings(ZmUi *ui);
void      zm_ui_refresh_runtime(ZmUi *ui);
void      zm_ui_launch_map(ZmUi *ui, const char *map_id);
void      zm_ui_launch_menu(ZmUi *ui);
void      zm_ui_inject_running(ZmUi *ui);

/* Pages */
GtkWidget *zm_ui_page_maps_new(ZmUi *ui);
GtkWidget *zm_ui_page_hotkeys_new(ZmUi *ui);
GtkWidget *zm_ui_page_settings_new(ZmUi *ui);
GtkWidget *zm_ui_page_about_new(ZmUi *ui);

/* Dynamic page rebuilds (defined in each page's translation unit). */
void zm_ui_maps_rebuild(ZmUi *ui);
void zm_ui_hotkeys_rebuild(ZmUi *ui);
void zm_ui_settings_refresh(ZmUi *ui);

#endif /* ZM_UI_PRIVATE_H */
