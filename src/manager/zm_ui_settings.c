/*
 * zm_ui_settings.c - Settings page: game/Wine paths, overlay preferences and
 *                    configuration maintenance actions.
 */
#include "zm_ui_private.h"
#include "zm_paths.h"

#include <string.h>

/* ------------------------------------------------------------------------- */
/* Small widget row helpers                                                  */
/* ------------------------------------------------------------------------- */

static GtkWidget *field_label(const char *text, const char *hint)
{
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
    gtk_box_pack_start(GTK_BOX(box), zm_ui_label_new(text, "field-label"), FALSE, FALSE, 0);
    if (hint != NULL) {
        GtkWidget *h = zm_ui_label_new(hint, "tiny");
        gtk_label_set_line_wrap(GTK_LABEL(h), TRUE);
        gtk_box_pack_start(GTK_BOX(box), h, FALSE, FALSE, 0);
    }
    return box;
}

static void on_browse_clicked(GtkButton *button, ZmUi *ui)
{
    GtkWidget *entry = g_object_get_data(G_OBJECT(button), "zm-entry");
    const char *title = g_object_get_data(G_OBJECT(button), "zm-title");
    if (entry == NULL || ui->window == NULL) {
        return;
    }
    GtkWidget *dialog = gtk_file_chooser_dialog_new(
        title != NULL ? title : "Select folder",
        GTK_WINDOW(ui->window), GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER,
        "_Cancel", GTK_RESPONSE_CANCEL,
        "_Select", GTK_RESPONSE_ACCEPT,
        NULL);
    const char *current = gtk_entry_get_text(GTK_ENTRY(entry));
    if (current != NULL && *current != '\0') {
        char *expanded = zm_paths_expand(current);
        if (g_file_test(expanded, G_FILE_TEST_IS_DIR)) {
            gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(dialog), expanded);
        }
        g_free(expanded);
    }
    if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
        char *folder = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog));
        if (folder != NULL) {
            gtk_entry_set_text(GTK_ENTRY(entry), folder);
            g_free(folder);
        }
    }
    gtk_widget_destroy(dialog);
}

/* Build a label + entry + Browse row. */
static GtkWidget *path_row(const char *label, const char *hint,
                           const char *initial, const char *browse_title,
                           GtkWidget **entry_out, ZmUi *ui)
{
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
    gtk_box_pack_start(GTK_BOX(box), field_label(label, hint), FALSE, FALSE, 0);
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *entry = gtk_entry_new();
    gtk_widget_set_hexpand(entry, TRUE);
    gtk_entry_set_text(GTK_ENTRY(entry), initial != NULL ? initial : "");
    gtk_box_pack_start(GTK_BOX(row), entry, TRUE, TRUE, 0);

    GtkWidget *browse = gtk_button_new_with_label("Browse…");
    zm_ui_add_class(browse, "secondary-button");
    g_object_set_data(G_OBJECT(browse), "zm-entry", entry);
    g_object_set_data_full(G_OBJECT(browse), "zm-title",
                           g_strdup(browse_title != NULL ? browse_title : "Select folder"),
                           g_free);
    g_signal_connect(browse, "clicked", G_CALLBACK(on_browse_clicked), ui);
    gtk_box_pack_start(GTK_BOX(row), browse, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(box), row, FALSE, FALSE, 0);
    *entry_out = entry;
    return box;
}

/* ------------------------------------------------------------------------- */
/* Value callbacks                                                           */
/* ------------------------------------------------------------------------- */

static void on_scale_changed(GtkRange *range, ZmUi *ui)
{
    double value = gtk_range_get_value(range);
    if (ui->settings_scale_value != NULL) {
        char *text = g_strdup_printf("%.2fx", value);
        gtk_label_set_text(GTK_LABEL(ui->settings_scale_value), text);
        g_free(text);
    }
    if (!ui->updating_widgets) {
        ui->config->overlay_scale = value;
    }
}

static void on_opacity_changed(GtkRange *range, ZmUi *ui)
{
    double value = gtk_range_get_value(range);
    if (ui->settings_opacity_value != NULL) {
        char *text = g_strdup_printf("%.0f%%", value * 100.0);
        gtk_label_set_text(GTK_LABEL(ui->settings_opacity_value), text);
        g_free(text);
    }
    if (!ui->updating_widgets) {
        ui->config->overlay_opacity = value;
    }
}

static void on_fps_switch_changed(GObject *object, GParamSpec *pspec, gpointer data)
{
    (void)pspec;
    ZmUi *ui = data;
    if (!ui->updating_widgets) {
        ui->config->show_fps = gtk_switch_get_active(GTK_SWITCH(object));
    }
}

static void on_theme_changed(GtkComboBox *combo, ZmUi *ui)
{
    if (ui->updating_widgets) {
        return;
    }
    const char *text = gtk_combo_box_get_active_id(combo);
    if (text != NULL) {
        g_free(ui->config->theme);
        ui->config->theme = g_strdup(text);
    }
}

/* ------------------------------------------------------------------------- */
/* Refresh / save / reload                                                   */
/* ------------------------------------------------------------------------- */

void zm_ui_settings_refresh(ZmUi *ui)
{
    if (ui == NULL) {
        return;
    }
    ui->updating_widgets = TRUE;
    if (ui->settings_game_entry != NULL) {
        gtk_entry_set_text(GTK_ENTRY(ui->settings_game_entry),
                           ui->config->game_dir != NULL ? ui->config->game_dir : "");
    }
    if (ui->settings_prefix_entry != NULL) {
        gtk_entry_set_text(GTK_ENTRY(ui->settings_prefix_entry),
                           ui->config->wine_prefix != NULL ? ui->config->wine_prefix : "");
    }
    if (ui->settings_wine_entry != NULL) {
        gtk_entry_set_text(GTK_ENTRY(ui->settings_wine_entry),
                           ui->config->wine_binary != NULL ? ui->config->wine_binary : "");
    }
    if (ui->settings_scale != NULL) {
        gtk_range_set_value(GTK_RANGE(ui->settings_scale), ui->config->overlay_scale);
    }
    if (ui->settings_opacity != NULL) {
        gtk_range_set_value(GTK_RANGE(ui->settings_opacity), ui->config->overlay_opacity);
    }
    if (ui->settings_scale_value != NULL) {
        char *text = g_strdup_printf("%.2fx", ui->config->overlay_scale);
        gtk_label_set_text(GTK_LABEL(ui->settings_scale_value), text);
        g_free(text);
    }
    if (ui->settings_opacity_value != NULL) {
        char *text = g_strdup_printf("%.0f%%", ui->config->overlay_opacity * 100.0);
        gtk_label_set_text(GTK_LABEL(ui->settings_opacity_value), text);
        g_free(text);
    }
    if (ui->sw_show_fps != NULL) {
        gtk_switch_set_active(GTK_SWITCH(ui->sw_show_fps), ui->config->show_fps);
    }
    if (ui->settings_theme_combo != NULL) {
        const char *theme = ui->config->theme != NULL ? ui->config->theme : "midnight";
        if (!gtk_combo_box_set_active_id(GTK_COMBO_BOX(ui->settings_theme_combo), theme)) {
            gtk_combo_box_set_active(GTK_COMBO_BOX(ui->settings_theme_combo), 0);
        }
    }
    if (ui->settings_path_label != NULL) {
        char *text = g_strdup_printf("%s\nLogs: %s", ui->config_path, zm_paths_log_dir());
        gtk_label_set_text(GTK_LABEL(ui->settings_path_label), text);
        g_free(text);
    }
    ui->updating_widgets = FALSE;
}

static gboolean apply_entries_to_config(ZmUi *ui, gboolean show_dialog)
{
    const char *game = gtk_entry_get_text(GTK_ENTRY(ui->settings_game_entry));
    const char *prefix = gtk_entry_get_text(GTK_ENTRY(ui->settings_prefix_entry));
    const char *wine = gtk_entry_get_text(GTK_ENTRY(ui->settings_wine_entry));

    char *game_trim = g_strstrip(g_strdup(game != NULL ? game : ""));
    char *prefix_trim = g_strstrip(g_strdup(prefix != NULL ? prefix : ""));
    char *wine_trim = g_strstrip(g_strdup(wine != NULL ? wine : ""));

    if (*game_trim == '\0' || *prefix_trim == '\0' || *wine_trim == '\0') {
        if (show_dialog) {
            zm_ui_error_dialog(ui, "Missing required path",
                               "Game directory, Wine prefix and Wine binary cannot be empty.");
        }
        zm_ui_set_status(ui, "Settings not saved: required path field is empty.", TRUE);
        g_free(game_trim);
        g_free(prefix_trim);
        g_free(wine_trim);
        return FALSE;
    }

    char *game_exp = zm_paths_expand(game_trim);
    char *prefix_exp = zm_paths_expand(prefix_trim);
    g_free(ui->config->game_dir);
    g_free(ui->config->wine_prefix);
    g_free(ui->config->wine_binary);
    ui->config->game_dir = game_exp;
    ui->config->wine_prefix = prefix_exp;
    ui->config->wine_binary = g_strdup(wine_trim);

    /* Read widgets that update the config through their own callbacks, for
     * completeness in case a signal was blocked while refreshing. */
    if (ui->settings_scale != NULL) {
        ui->config->overlay_scale = gtk_range_get_value(GTK_RANGE(ui->settings_scale));
    }
    if (ui->settings_opacity != NULL) {
        ui->config->overlay_opacity = gtk_range_get_value(GTK_RANGE(ui->settings_opacity));
    }
    if (ui->sw_show_fps != NULL) {
        ui->config->show_fps = gtk_switch_get_active(GTK_SWITCH(ui->sw_show_fps));
    }
    if (ui->settings_theme_combo != NULL) {
        const char *theme = gtk_combo_box_get_active_id(GTK_COMBO_BOX(ui->settings_theme_combo));
        g_free(ui->config->theme);
        ui->config->theme = g_strdup(theme != NULL ? theme : "midnight");
    }

    g_free(game_trim);
    g_free(prefix_trim);
    g_free(wine_trim);
    return TRUE;
}

static void on_save_settings(GtkButton *button, ZmUi *ui)
{
    (void)button;
    if (!apply_entries_to_config(ui, TRUE)) {
        return;
    }
    if (!zm_ui_save_config(ui)) {
        return;
    }
    zm_ui_refresh_maps(ui);
    zm_ui_refresh_hotkeys(ui);
    zm_ui_settings_refresh(ui);

    char *exe = g_build_filename(ui->config->game_dir, "BlackOps.exe", NULL);
    gboolean exe_exists = zm_paths_file_exists(exe);
    g_free(exe);
    if (exe_exists) {
        zm_ui_set_status(ui, "Settings saved. Game directory verified (BlackOps.exe found).", FALSE);
    } else {
        zm_ui_set_status(ui,
                         "Settings saved, but BlackOps.exe was not found in the selected game directory.",
                         TRUE);
    }
    zm_ui_refresh_runtime(ui);
}

static void on_reload_settings(GtkButton *button, ZmUi *ui)
{
    (void)button;
    GError *error = NULL;
    if (!zm_config_load(ui->config, ui->config_path, &error)) {
        zm_ui_error_dialog(ui, "Could not reload config.ini",
                           error != NULL ? error->message : NULL);
        if (error != NULL) {
            g_error_free(error);
        }
        return;
    }
    zm_ui_refresh_maps(ui);
    zm_ui_refresh_hotkeys(ui);
    zm_ui_settings_refresh(ui);
    zm_ui_set_status(ui, "Settings reloaded from config.ini.", FALSE);
    zm_ui_refresh_runtime(ui);
}

static void on_reset_hotkeys(GtkButton *button, ZmUi *ui)
{
    (void)button;
    zm_config_reset_hotkeys(ui->config);
    if (zm_ui_save_config(ui)) {
        zm_ui_refresh_hotkeys(ui);
        zm_ui_set_status(ui, "Hotkeys reset to defaults and saved.", FALSE);
    }
}

static void on_reset_all(GtkButton *button, ZmUi *ui)
{
    (void)button;
    GtkWidget *dialog = gtk_message_dialog_new(
        GTK_WINDOW(ui->window), GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        GTK_MESSAGE_QUESTION, GTK_BUTTONS_YES_NO,
        "Reset all settings to defaults?");
    gtk_window_set_title(GTK_WINDOW(dialog), "Reset settings");
    gtk_message_dialog_format_secondary_text(
        GTK_MESSAGE_DIALOG(dialog),
        "Game path, launch options, overlay preferences and hotkeys will be reset to their defaults. "
        "This does not modify the game installation.");
    int response = gtk_dialog_run(GTK_DIALOG(dialog));
    gtk_widget_destroy(dialog);
    if (response != GTK_RESPONSE_YES) {
        return;
    }
    zm_config_set_defaults(ui->config);
    if (zm_ui_save_config(ui)) {
        zm_ui_refresh_maps(ui);
        zm_ui_refresh_hotkeys(ui);
        zm_ui_settings_refresh(ui);
        zm_ui_set_status(ui, "All settings reset to defaults.", FALSE);
        zm_ui_refresh_runtime(ui);
    }
}

/* ------------------------------------------------------------------------- */
/* Page construction                                                         */
/* ------------------------------------------------------------------------- */

GtkWidget *zm_ui_page_settings_new(ZmUi *ui)
{
    GtkWidget *page = zm_ui_box_new(GTK_ORIENTATION_VERTICAL, 16, "page");
    gtk_widget_set_hexpand(page, TRUE);

    GtkWidget *header = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
    gtk_box_pack_start(GTK_BOX(header), zm_ui_label_new("Settings", "page-title"), FALSE, FALSE, 0);
    GtkWidget *subtitle = zm_ui_label_new(
        "Paths and overlay preferences. Changes are written to config.ini and picked up by the next launch.",
        "page-subtitle");
    gtk_label_set_line_wrap(GTK_LABEL(subtitle), TRUE);
    gtk_box_pack_start(GTK_BOX(header), subtitle, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), header, FALSE, FALSE, 0);

    /* Game & Wine paths */
    GtkWidget *paths_panel = zm_ui_box_new(GTK_ORIENTATION_VERTICAL, 12, "panel");
    gtk_box_pack_start(GTK_BOX(paths_panel), zm_ui_label_new("GAME & WINE", "section-title"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(paths_panel),
                       path_row("Game directory",
                                "Folder containing BlackOps.exe, zone/ and main/.",
                                ui->config->game_dir, "Select the Call of Duty - Black Ops folder",
                                &ui->settings_game_entry, ui),
                       FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(paths_panel),
                       path_row("Wine prefix",
                                "WINEPREFIX used for both the game and the injector helper.",
                                ui->config->wine_prefix, "Select the Wine prefix folder",
                                &ui->settings_prefix_entry, ui),
                       FALSE, FALSE, 0);

    GtkWidget *wine_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
    gtk_box_pack_start(GTK_BOX(wine_box),
                       field_label("Wine binary",
                                   "Command name on PATH (wine) or an absolute path such as /usr/bin/wine."),
                       FALSE, FALSE, 0);
    GtkWidget *wine_entry = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(wine_entry),
                       ui->config->wine_binary != NULL ? ui->config->wine_binary : "wine");
    ui->settings_wine_entry = wine_entry;
    gtk_box_pack_start(GTK_BOX(wine_box), wine_entry, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(paths_panel), wine_box, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), paths_panel, FALSE, FALSE, 0);

    /* Overlay preferences */
    GtkWidget *overlay_panel = zm_ui_box_new(GTK_ORIENTATION_VERTICAL, 14, "panel");
    gtk_box_pack_start(GTK_BOX(overlay_panel), zm_ui_label_new("OVERLAY PREFERENCES", "section-title"), FALSE, FALSE, 0);

    GtkWidget *scale_head = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *scale_text = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
    gtk_box_pack_start(GTK_BOX(scale_text), zm_ui_label_new("Overlay scale", "field-label"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(scale_text), zm_ui_label_new("Scales the in-game menu and fonts (0.75x – 1.75x).", "tiny"), FALSE, FALSE, 0);
    gtk_widget_set_hexpand(scale_text, TRUE);
    GtkWidget *scale_value = gtk_label_new("1.00x");
    zm_ui_add_class(scale_value, "keycap");
    gtk_widget_set_valign(scale_value, GTK_ALIGN_CENTER);
    ui->settings_scale_value = scale_value;
    gtk_box_pack_start(GTK_BOX(scale_head), scale_text, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(scale_head), scale_value, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(overlay_panel), scale_head, FALSE, FALSE, 0);

    GtkWidget *scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0.75, 1.75, 0.05);
    gtk_scale_set_value_pos(GTK_SCALE(scale), GTK_POS_LEFT);
    gtk_range_set_value(GTK_RANGE(scale), ui->config->overlay_scale);
    g_signal_connect(scale, "value-changed", G_CALLBACK(on_scale_changed), ui);
    ui->settings_scale = scale;
    gtk_box_pack_start(GTK_BOX(overlay_panel), scale, FALSE, FALSE, 0);

    GtkWidget *opacity_head = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *opacity_text = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
    gtk_box_pack_start(GTK_BOX(opacity_text), zm_ui_label_new("Overlay opacity", "field-label"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(opacity_text), zm_ui_label_new("Window background opacity for the in-game menu (50% – 100%).", "tiny"), FALSE, FALSE, 0);
    gtk_widget_set_hexpand(opacity_text, TRUE);
    GtkWidget *opacity_value = gtk_label_new("94%");
    zm_ui_add_class(opacity_value, "keycap");
    gtk_widget_set_valign(opacity_value, GTK_ALIGN_CENTER);
    ui->settings_opacity_value = opacity_value;
    gtk_box_pack_start(GTK_BOX(opacity_head), opacity_text, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(opacity_head), opacity_value, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(overlay_panel), opacity_head, FALSE, FALSE, 0);

    GtkWidget *opacity = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0.50, 1.00, 0.02);
    gtk_scale_set_value_pos(GTK_SCALE(opacity), GTK_POS_LEFT);
    gtk_range_set_value(GTK_RANGE(opacity), ui->config->overlay_opacity);
    g_signal_connect(opacity, "value-changed", G_CALLBACK(on_opacity_changed), ui);
    ui->settings_opacity = opacity;
    gtk_box_pack_start(GTK_BOX(overlay_panel), opacity, FALSE, FALSE, 0);

    GtkWidget *fps_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *fps_text = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
    gtk_box_pack_start(GTK_BOX(fps_text), zm_ui_label_new("Show FPS counter", "field-label"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(fps_text), zm_ui_label_new("Draws a small frame-rate readout in the overlay header.", "tiny"), FALSE, FALSE, 0);
    gtk_widget_set_hexpand(fps_text, TRUE);
    GtkWidget *fps_sw = gtk_switch_new();
    gtk_switch_set_active(GTK_SWITCH(fps_sw), ui->config->show_fps);
    gtk_widget_set_valign(fps_sw, GTK_ALIGN_CENTER);
    g_signal_connect(fps_sw, "notify::active", G_CALLBACK(on_fps_switch_changed), ui);
    ui->sw_show_fps = fps_sw;
    gtk_box_pack_start(GTK_BOX(fps_row), fps_text, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(fps_row), fps_sw, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(overlay_panel), fps_row, FALSE, FALSE, 0);

    GtkWidget *theme_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *theme_text = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
    gtk_box_pack_start(GTK_BOX(theme_text), zm_ui_label_new("Overlay accent theme", "field-label"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(theme_text), zm_ui_label_new("Accent color preset used by the in-game menu.", "tiny"), FALSE, FALSE, 0);
    gtk_widget_set_hexpand(theme_text, TRUE);
    GtkWidget *combo = gtk_combo_box_text_new();
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(combo), "reddot", "Red Dot (classic lobby)");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(combo), "midnight", "Midnight (toxic green)");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(combo), "emerald", "Emerald (teal)");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(combo), "amber", "Amber (orange)");
    g_signal_connect(combo, "changed", G_CALLBACK(on_theme_changed), ui);
    ui->settings_theme_combo = combo;
    gtk_box_pack_start(GTK_BOX(theme_row), theme_text, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(theme_row), combo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(overlay_panel), theme_row, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), overlay_panel, FALSE, FALSE, 0);

    /* Configuration & logs */
    GtkWidget *cfg_panel = zm_ui_box_new(GTK_ORIENTATION_VERTICAL, 5, "panel-quiet");
    gtk_box_pack_start(GTK_BOX(cfg_panel), zm_ui_label_new("CONFIGURATION & LOGS", "section-title"), FALSE, FALSE, 0);
    GtkWidget *path_label = zm_ui_label_new("", "mono");
    gtk_label_set_line_wrap(GTK_LABEL(path_label), TRUE);
    gtk_label_set_selectable(GTK_LABEL(path_label), TRUE);
    ui->settings_path_label = path_label;
    gtk_box_pack_start(GTK_BOX(cfg_panel), path_label, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), cfg_panel, FALSE, FALSE, 0);

    /* Action buttons */
    GtkWidget *actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *save = gtk_button_new_with_label("Save settings");
    zm_ui_add_class(save, "primary-button");
    g_signal_connect(save, "clicked", G_CALLBACK(on_save_settings), ui);
    gtk_box_pack_start(GTK_BOX(actions), save, FALSE, FALSE, 0);

    GtkWidget *reload = gtk_button_new_with_label("Reload from disk");
    zm_ui_add_class(reload, "secondary-button");
    g_signal_connect(reload, "clicked", G_CALLBACK(on_reload_settings), ui);
    gtk_box_pack_start(GTK_BOX(actions), reload, FALSE, FALSE, 0);

    GtkWidget *reset_keys = gtk_button_new_with_label("Reset hotkeys");
    zm_ui_add_class(reset_keys, "secondary-button");
    g_signal_connect(reset_keys, "clicked", G_CALLBACK(on_reset_hotkeys), ui);
    gtk_box_pack_start(GTK_BOX(actions), reset_keys, FALSE, FALSE, 0);

    GtkWidget *reset_all = gtk_button_new_with_label("Reset all settings");
    zm_ui_add_class(reset_all, "danger-button");
    g_signal_connect(reset_all, "clicked", G_CALLBACK(on_reset_all), ui);
    gtk_box_pack_end(GTK_BOX(actions), reset_all, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), actions, FALSE, FALSE, 0);

    zm_ui_settings_refresh(ui);
    return page;
}
