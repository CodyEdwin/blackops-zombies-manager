/*
 * zm_ui_hotkeys.c - Hotkeys reference page.
 *
 * Lists every hotkeyable action from the shared ZM_HOTKEY_DEFAULTS table, the
 * active binding loaded from config.ini and the factory default. Editing live
 * bindings happens in the in-game overlay's Hotkeys tab (click-to-capture).
 */
#include "zm_ui_private.h"

static void clear_box(GtkWidget *box)
{
    GList *children = gtk_container_get_children(GTK_CONTAINER(box));
    for (GList *l = children; l != NULL; l = l->next) {
        gtk_widget_destroy(GTK_WIDGET(l->data));
    }
    g_list_free(children);
}

void zm_ui_hotkeys_rebuild(ZmUi *ui)
{
    if (ui == NULL || ui->hotkeys_list == NULL) {
        return;
    }
    clear_box(ui->hotkeys_list);

    for (int i = 0; i < ZM_HOTKEY_DEFAULT_COUNT; ++i) {
        const ZmHotkeyDefault *def = &ZM_HOTKEY_DEFAULTS[i];
        const char *active = zm_config_get_hotkey(ui->config, def->id);

        GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 14);
        zm_ui_add_class(row, "hotkey-row");

        GtkWidget *text = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
        gtk_widget_set_hexpand(text, TRUE);
        GtkWidget *label = zm_ui_label_new(def->label, "field-label");
        GtkWidget *desc = zm_ui_label_new(def->description, "tiny");
        gtk_label_set_line_wrap(GTK_LABEL(desc), TRUE);
        gtk_box_pack_start(GTK_BOX(text), label, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(text), desc, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(row), text, TRUE, TRUE, 0);

        GtkWidget *active_cap = gtk_label_new(active);
        zm_ui_add_class(active_cap, "keycap");
        gtk_label_set_xalign(GTK_LABEL(active_cap), 0.5f);
        gtk_widget_set_size_request(active_cap, 112, -1);
        gtk_widget_set_valign(active_cap, GTK_ALIGN_CENTER);
        gtk_widget_set_tooltip_text(active_cap, "Active binding (config.ini [hotkeys])");
        gtk_box_pack_start(GTK_BOX(row), active_cap, FALSE, FALSE, 0);

        GtkWidget *default_cap = gtk_label_new(def->default_key);
        zm_ui_add_class(default_cap, "keycap");
        zm_ui_add_class(default_cap, "keycap-default");
        gtk_label_set_xalign(GTK_LABEL(default_cap), 0.5f);
        gtk_widget_set_size_request(default_cap, 112, -1);
        gtk_widget_set_valign(default_cap, GTK_ALIGN_CENTER);
        gtk_widget_set_tooltip_text(default_cap, "Factory default binding");
        gtk_box_pack_start(GTK_BOX(row), default_cap, FALSE, FALSE, 0);

        gtk_box_pack_start(GTK_BOX(ui->hotkeys_list), row, FALSE, FALSE, 0);
        gtk_widget_show_all(row);
    }
}

static void on_reload_config(GtkButton *button, ZmUi *ui)
{
    (void)button;
    GError *error = NULL;
    if (!zm_config_load(ui->config, ui->config_path, &error)) {
        zm_ui_error_dialog(ui, "Could not reload config.ini",
                           error != NULL ? error->message : NULL);
        zm_ui_set_status(ui, "Reload failed: config.ini could not be parsed.", TRUE);
        if (error != NULL) {
            g_error_free(error);
        }
        return;
    }
    zm_ui_refresh_maps(ui);
    zm_ui_refresh_hotkeys(ui);
    zm_ui_refresh_settings(ui);
    zm_ui_set_status(ui, "Reloaded config.ini (launch options, hotkeys and overlay settings).", FALSE);
}

GtkWidget *zm_ui_page_hotkeys_new(ZmUi *ui)
{
    GtkWidget *page = zm_ui_box_new(GTK_ORIENTATION_VERTICAL, 16, "page");
    gtk_widget_set_hexpand(page, TRUE);

    GtkWidget *header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    GtkWidget *head_text = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
    gtk_box_pack_start(GTK_BOX(head_text), zm_ui_label_new("Hotkeys", "page-title"), FALSE, FALSE, 0);
    GtkWidget *subtitle = zm_ui_label_new(
        "Live bindings for the in-game mod menu. Hotkeys only fire while the Black Ops window is focused.",
        "page-subtitle");
    gtk_label_set_line_wrap(GTK_LABEL(subtitle), TRUE);
    gtk_box_pack_start(GTK_BOX(head_text), subtitle, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(header), head_text, TRUE, TRUE, 0);

    GtkWidget *reload = gtk_button_new_with_label("⟳  Reload config.ini");
    zm_ui_add_class(reload, "secondary-button");
    gtk_widget_set_valign(reload, GTK_ALIGN_CENTER);
    g_signal_connect(reload, "clicked", G_CALLBACK(on_reload_config), ui);
    gtk_box_pack_end(GTK_BOX(header), reload, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), header, FALSE, FALSE, 0);

    /* Column captions matching the row layout below. */
    GtkWidget *captions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 14);
    GtkWidget *cap_action = zm_ui_label_new("ACTION", "tiny");
    gtk_widget_set_hexpand(cap_action, TRUE);
    GtkWidget *cap_active = zm_ui_label_new("ACTIVE KEY", "tiny");
    gtk_widget_set_size_request(cap_active, 112, -1);
    gtk_label_set_xalign(GTK_LABEL(cap_active), 0.5f);
    GtkWidget *cap_default = zm_ui_label_new("DEFAULT", "tiny");
    gtk_widget_set_size_request(cap_default, 112, -1);
    gtk_label_set_xalign(GTK_LABEL(cap_default), 0.5f);
    gtk_box_pack_start(GTK_BOX(captions), cap_action, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(captions), cap_active, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(captions), cap_default, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), captions, FALSE, FALSE, 0);

    GtkWidget *list = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    ui->hotkeys_list = list;
    gtk_box_pack_start(GTK_BOX(page), list, FALSE, FALSE, 0);

    GtkWidget *help = zm_ui_box_new(GTK_ORIENTATION_VERTICAL, 4, "panel");
    gtk_box_pack_start(GTK_BOX(help), zm_ui_label_new("CHANGING A HOTKEY", "section-title"), FALSE, FALSE, 0);
    char *steps_text = g_strdup_printf(
        "1.  Press %s in-game to open the mod menu.\n"
        "2.  Open the Hotkeys tab and click Capture next to an action.\n"
        "3.  Press the new key combination (e.g. Ctrl+F1 or Mouse4).\n"
        "4.  The binding is saved immediately to config.ini; use Reload config.ini above to refresh this page.",
        zm_config_get_hotkey(ui->config, ZM_ACTION_TOGGLE_MENU));
    GtkWidget *steps = zm_ui_label_new(steps_text, "muted");
    g_free(steps_text);
    gtk_label_set_line_wrap(GTK_LABEL(steps), TRUE);
    gtk_box_pack_start(GTK_BOX(help), steps, FALSE, FALSE, 0);
    GtkWidget *syntax = zm_ui_label_new(
        "Syntax: single keys (+, 1, F1, Home, letters), modifiers (Ctrl+, Alt+, Shift+) and Mouse4 / Mouse5. "
        "The plus toggle also works on the numpad + key.",
        "tiny");
    gtk_label_set_line_wrap(GTK_LABEL(syntax), TRUE);
    gtk_box_pack_start(GTK_BOX(help), syntax, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), help, FALSE, FALSE, 0);

    zm_ui_hotkeys_rebuild(ui);
    return page;
}
