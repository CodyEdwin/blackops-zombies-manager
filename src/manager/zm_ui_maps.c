/*
 * zm_ui_maps.c - Play page: map cards, launch options and quick launch panel.
 */
#include "zm_ui_private.h"

#include <string.h>

enum {
    FIELD_INJECT = 1,
    FIELD_CONSOLE,
    FIELD_FULLSCREEN
};

/* Destroy all children of a GtkBox so it can be rebuilt in place. */
static void clear_box(GtkWidget *box)
{
    GList *children = gtk_container_get_children(GTK_CONTAINER(box));
    for (GList *l = children; l != NULL; l = l->next) {
        gtk_widget_destroy(GTK_WIDGET(l->data));
    }
    g_list_free(children);
}

static GtkWidget *make_pill(const char *text, const char *css_class)
{
    GtkWidget *pill = gtk_label_new(text);
    zm_ui_add_class(pill, "pill");
    zm_ui_add_class(pill, css_class);
    gtk_widget_set_valign(pill, GTK_ALIGN_CENTER);
    return pill;
}

static void on_map_play_clicked(GtkButton *button, ZmUi *ui)
{
    const char *map_id = g_object_get_data(G_OBJECT(button), "zm-map-id");
    if (map_id != NULL) {
        zm_ui_launch_map(ui, map_id);
    }
}

static void on_option_switch_notify(GObject *object, GParamSpec *pspec, gpointer data)
{
    (void)pspec;
    ZmUi *ui = data;
    if (ui == NULL || ui->updating_widgets) {
        return;
    }
    int field = GPOINTER_TO_INT(g_object_get_data(object, "zm-field"));
    gboolean active = gtk_switch_get_active(GTK_SWITCH(object));
    switch (field) {
    case FIELD_INJECT:
        ui->config->inject_overlay = active;
        break;
    case FIELD_CONSOLE:
        ui->config->enable_console = active;
        break;
    case FIELD_FULLSCREEN:
        ui->config->fullscreen = active;
        break;
    default:
        return;
    }
    if (zm_ui_save_config(ui)) {
        zm_ui_set_status(ui, active ? "Launch option enabled and saved."
                                    : "Launch option disabled and saved.",
                         FALSE);
    }
}

static GtkWidget *make_option_row(ZmUi *ui, const char *title, const char *hint,
                                  gboolean active, int field, GtkWidget **switch_out)
{
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);

    GtkWidget *text = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
    GtkWidget *title_label = zm_ui_label_new(title, "field-label");
    GtkWidget *hint_label = zm_ui_label_new(hint, "tiny");
    gtk_label_set_line_wrap(GTK_LABEL(hint_label), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(hint_label), 30);
    gtk_box_pack_start(GTK_BOX(text), title_label, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(text), hint_label, FALSE, FALSE, 0);
    gtk_widget_set_hexpand(text, TRUE);
    gtk_box_pack_start(GTK_BOX(row), text, TRUE, TRUE, 0);

    GtkWidget *sw = gtk_switch_new();
    gtk_switch_set_active(GTK_SWITCH(sw), active);
    gtk_widget_set_valign(sw, GTK_ALIGN_CENTER);
    g_object_set_data(G_OBJECT(sw), "zm-field", GINT_TO_POINTER(field));
    g_signal_connect(sw, "notify::active", G_CALLBACK(on_option_switch_notify), ui);
    gtk_box_pack_end(GTK_BOX(row), sw, FALSE, FALSE, 0);

    if (switch_out != NULL) {
        *switch_out = sw;
    }
    return row;
}

static GtkWidget *make_map_card(ZmUi *ui, const ZmMapInfo *map)
{
    GtkWidget *card = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    zm_ui_add_class(card, "map-card");
    gboolean is_last = g_strcmp0(ui->config->last_map, map->id) == 0;
    if (is_last) {
        zm_ui_add_class(card, "map-card-last");
    }

    /* Left colored accent strip communicates map state at a glance. */
    GtkWidget *accent = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_size_request(accent, 5, -1);
    if (!map->installed) {
        zm_ui_add_class(accent, "map-accent-missing");
    } else if (map->dlc) {
        zm_ui_add_class(accent, "map-accent-dlc");
    } else {
        zm_ui_add_class(accent, "map-accent-base");
    }
    gtk_box_pack_start(GTK_BOX(card), accent, FALSE, FALSE, 0);

    GtkWidget *body = zm_ui_box_new(GTK_ORIENTATION_VERTICAL, 6, "map-body");
    gtk_widget_set_hexpand(body, TRUE);
    gtk_box_pack_start(GTK_BOX(card), body, TRUE, TRUE, 0);

    GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *title = zm_ui_label_new(map->title, "map-title");
    gtk_box_pack_start(GTK_BOX(top), title, FALSE, FALSE, 0);

    if (is_last) {
        gtk_box_pack_start(GTK_BOX(top), make_pill("LAST PLAYED", "pill-last"), FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(top), make_pill(map->dlc ? "DLC" : "BASE",
                                               map->dlc ? "pill-dlc" : "pill-base"),
                       FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(top),
                       map->installed ? make_pill("INSTALLED", "pill-installed")
                                      : make_pill("NOT INSTALLED", "pill-missing"),
                       FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(body), top, FALSE, FALSE, 0);

    GtkWidget *desc = zm_ui_label_new(map->description, "map-desc");
    gtk_label_set_line_wrap(GTK_LABEL(desc), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(desc), 72);
    gtk_box_pack_start(GTK_BOX(body), desc, FALSE, FALSE, 0);

    GtkWidget *bottom = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    char *meta = g_strdup_printf("%s  ·  zone/Common/%s", map->pack, map->zone_file);
    GtkWidget *meta_label = zm_ui_label_new(meta, "map-meta");
    g_free(meta);
    gtk_box_pack_start(GTK_BOX(bottom), meta_label, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bottom), gtk_label_new(""), TRUE, TRUE, 0);

    GtkWidget *play = gtk_button_new_with_label(map->installed ? "▶  Play map" : "Not installed");
    if (map->installed) {
        zm_ui_add_class(play, "primary-button");
        g_object_set_data_full(G_OBJECT(play), "zm-map-id", g_strdup(map->id), g_free);
        g_signal_connect(play, "clicked", G_CALLBACK(on_map_play_clicked), ui);
        gtk_widget_set_tooltip_text(play, "Launch Black Ops directly into this map with the current launch options");
    } else {
        zm_ui_add_class(play, "secondary-button");
        gtk_widget_set_sensitive(play, FALSE);
        gtk_widget_set_tooltip_text(play, "This map's zone/Common .ff file is not installed");
    }
    gtk_box_pack_end(GTK_BOX(bottom), play, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(body), bottom, FALSE, FALSE, 0);

    gtk_widget_set_tooltip_text(card, map->description);
    return card;
}

void zm_ui_maps_rebuild(ZmUi *ui)
{
    if (ui == NULL || ui->maps_list == NULL) {
        return;
    }
    clear_box(ui->maps_list);

    guint installed = 0;
    guint total = zm_maps_count(ui->maps);
    for (guint i = 0; i < total; ++i) {
        const ZmMapInfo *m = zm_maps_at(ui->maps, i);
        if (m != NULL && m->installed) {
            installed++;
        }
    }

    if (ui->maps_summary != NULL) {
        if (installed == 0) {
            char *text = g_strdup_printf(
                "No Zombies map files found under %s/zone/Common. Check the game directory in Settings.",
                ui->config->game_dir != NULL ? ui->config->game_dir : "(not set)");
            gtk_label_set_text(GTK_LABEL(ui->maps_summary), text);
            g_free(text);
        } else {
            char *text = g_strdup_printf(
                "%u of %u Zombies maps installed  ·  base maps launch directly, installed DLC is detected automatically",
                installed, total);
            gtk_label_set_text(GTK_LABEL(ui->maps_summary), text);
            g_free(text);
        }
    }

    for (guint i = 0; i < total; ++i) {
        const ZmMapInfo *m = zm_maps_at(ui->maps, i);
        if (m == NULL) {
            continue;
        }
        GtkWidget *card = make_map_card(ui, m);
        gtk_box_pack_start(GTK_BOX(ui->maps_list), card, FALSE, FALSE, 0);
        gtk_widget_show_all(card);
    }

    /* Sync option switches with the config without triggering save callbacks. */
    ui->updating_widgets = TRUE;
    if (ui->sw_inject != NULL) {
        gtk_switch_set_active(GTK_SWITCH(ui->sw_inject), ui->config->inject_overlay);
    }
    if (ui->sw_console != NULL) {
        gtk_switch_set_active(GTK_SWITCH(ui->sw_console), ui->config->enable_console);
    }
    if (ui->sw_fullscreen != NULL) {
        gtk_switch_set_active(GTK_SWITCH(ui->sw_fullscreen), ui->config->fullscreen);
    }
    ui->updating_widgets = FALSE;
}

static void on_rescan_clicked(GtkButton *button, ZmUi *ui)
{
    (void)button;
    zm_ui_refresh_maps(ui);
    zm_ui_set_status(ui, "Map scan complete.", FALSE);
}

static void on_play_menu_clicked(GtkButton *button, ZmUi *ui)
{
    (void)button;
    zm_ui_launch_menu(ui);
}

static void on_inject_clicked(GtkButton *button, ZmUi *ui)
{
    (void)button;
    zm_ui_inject_running(ui);
}

GtkWidget *zm_ui_page_maps_new(ZmUi *ui)
{
    GtkWidget *page = zm_ui_box_new(GTK_ORIENTATION_VERTICAL, 18, "page");
    gtk_widget_set_hexpand(page, TRUE);

    /* Page header */
    GtkWidget *header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    GtkWidget *head_text = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
    GtkWidget *title = zm_ui_label_new("Zombies Maps", "page-title");
    GtkWidget *subtitle = zm_ui_label_new(
        "Pick a map to boot straight into solo Zombies. Launch options apply to both map and main-menu starts.",
        "page-subtitle");
    gtk_label_set_line_wrap(GTK_LABEL(subtitle), TRUE);
    gtk_box_pack_start(GTK_BOX(head_text), title, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(head_text), subtitle, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(header), head_text, TRUE, TRUE, 0);

    GtkWidget *rescan = gtk_button_new_with_label("⟳  Rescan maps");
    zm_ui_add_class(rescan, "secondary-button");
    gtk_widget_set_valign(rescan, GTK_ALIGN_CENTER);
    g_signal_connect(rescan, "clicked", G_CALLBACK(on_rescan_clicked), ui);
    gtk_box_pack_end(GTK_BOX(header), rescan, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), header, FALSE, FALSE, 0);

    /* Two-column body: map list + action panel */
    GtkWidget *body = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 18);
    gtk_box_pack_start(GTK_BOX(page), body, TRUE, TRUE, 0);

    GtkWidget *left = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_hexpand(left, TRUE);
    GtkWidget *summary = zm_ui_label_new("", "muted");
    gtk_label_set_line_wrap(GTK_LABEL(summary), TRUE);
    ui->maps_summary = summary;
    gtk_box_pack_start(GTK_BOX(left), summary, FALSE, FALSE, 0);

    GtkWidget *maps_list = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    ui->maps_list = maps_list;
    gtk_box_pack_start(GTK_BOX(left), maps_list, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(body), left, TRUE, TRUE, 0);

    GtkWidget *right = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    gtk_widget_set_size_request(right, 348, -1);

    /* Launch options panel */
    GtkWidget *options = zm_ui_box_new(GTK_ORIENTATION_VERTICAL, 12, "panel");
    gtk_box_pack_start(GTK_BOX(options), zm_ui_label_new("LAUNCH OPTIONS", "section-title"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(options),
                       make_option_row(ui, "Inject mod menu overlay",
                                       "Loads the in-game Dear ImGui menu after the game starts.",
                                       ui->config->inject_overlay, FIELD_INJECT, &ui->sw_inject),
                       FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(options),
                       make_option_row(ui, "Developer console",
                                       "Sets monkeytoy=0 so the game console can run commands.",
                                       ui->config->enable_console, FIELD_CONSOLE, &ui->sw_console),
                       FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(options),
                       make_option_row(ui, "Fullscreen",
                                       "Pass r_fullscreen to Black Ops on launch.",
                                       ui->config->fullscreen, FIELD_FULLSCREEN, &ui->sw_fullscreen),
                       FALSE, FALSE, 0);

    GtkWidget *rule = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_size_request(rule, -1, 1);
    zm_ui_add_class(rule, "section-rule");
    gtk_box_pack_start(GTK_BOX(options), rule, FALSE, FALSE, 0);

    GtkWidget *menu_btn = gtk_button_new_with_label("▶  Play main menu");
    zm_ui_add_class(menu_btn, "secondary-button");
    gtk_widget_set_halign(menu_btn, GTK_ALIGN_FILL);
    g_signal_connect(menu_btn, "clicked", G_CALLBACK(on_play_menu_clicked), ui);
    gtk_box_pack_start(GTK_BOX(options), menu_btn, FALSE, FALSE, 0);

    GtkWidget *inject_btn = gtk_button_new_with_label("⇩  Inject into running game");
    zm_ui_add_class(inject_btn, "secondary-button");
    gtk_widget_set_halign(inject_btn, GTK_ALIGN_FILL);
    gtk_widget_set_tooltip_text(inject_btn, "Attach the mod menu to a Black Ops process that is already running");
    g_signal_connect(inject_btn, "clicked", G_CALLBACK(on_inject_clicked), ui);
    gtk_box_pack_start(GTK_BOX(options), inject_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(right), options, FALSE, FALSE, 0);

    /* Overlay status panel */
    GtkWidget *overlay = zm_ui_box_new(GTK_ORIENTATION_VERTICAL, 6, "panel");
    gtk_box_pack_start(GTK_BOX(overlay), zm_ui_label_new("IN-GAME MOD MENU", "section-title"), FALSE, FALSE, 0);
    char *hint_text = g_strdup_printf(
        "Press %s once the game is rendering. The menu has tabs for Player, Weapons, "
        "Zombies, Round, Perks, Teleport, Hotkeys and Settings.",
        zm_config_get_hotkey(ui->config, ZM_ACTION_TOGGLE_MENU));
    GtkWidget *hint = zm_ui_label_new(hint_text, "muted");
    g_free(hint_text);
    gtk_label_set_line_wrap(GTK_LABEL(hint), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(hint), 38);
    gtk_box_pack_start(GTK_BOX(overlay), hint, FALSE, FALSE, 0);

    GtkWidget *injector_status = zm_ui_label_new("Injector log: no injections yet", "tiny");
    gtk_label_set_line_wrap(GTK_LABEL(injector_status), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(injector_status), 42);
    gtk_label_set_selectable(GTK_LABEL(injector_status), TRUE);
    ui->injector_status_label = injector_status;
    gtk_box_pack_start(GTK_BOX(overlay), injector_status, FALSE, FALSE, 0);

    GtkWidget *overlay_status = zm_ui_label_new("Overlay log: (not resolved)", "tiny");
    gtk_label_set_line_wrap(GTK_LABEL(overlay_status), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(overlay_status), 42);
    gtk_label_set_selectable(GTK_LABEL(overlay_status), TRUE);
    ui->overlay_status_label = overlay_status;
    gtk_box_pack_start(GTK_BOX(overlay), overlay_status, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(right), overlay, FALSE, FALSE, 0);

    /* Config path reminder panel */
    GtkWidget *paths = zm_ui_box_new(GTK_ORIENTATION_VERTICAL, 4, "panel-quiet");
    gtk_box_pack_start(GTK_BOX(paths), zm_ui_label_new("CONFIGURATION", "section-title"), FALSE, FALSE, 0);
    GtkWidget *cfg_label = zm_ui_label_new(ui->config_path, "mono");
    gtk_label_set_line_wrap(GTK_LABEL(cfg_label), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(cfg_label), 44);
    gtk_label_set_selectable(GTK_LABEL(cfg_label), TRUE);
    gtk_box_pack_start(GTK_BOX(paths), cfg_label, FALSE, FALSE, 0);
    GtkWidget *cfg_hint = zm_ui_label_new(
        "Shared by the launcher and overlay. Hotkey edits inside the game are saved here immediately.",
        "tiny");
    gtk_label_set_line_wrap(GTK_LABEL(cfg_hint), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(cfg_hint), 44);
    gtk_box_pack_start(GTK_BOX(paths), cfg_hint, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(right), paths, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(body), right, FALSE, FALSE, 0);

    ui->maps_list = maps_list;
    zm_ui_maps_rebuild(ui);
    return page;
}
