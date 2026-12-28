/*
 * zm_ui_about.c - About page with feature overview, docs pointers and the
 *                 solo/offline scope disclaimer.
 */
#include "zm_ui_private.h"
#include "zm_paths.h"

static GtkWidget *bullet(const char *text, const char *css_class)
{
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *dot = gtk_label_new("•");
    zm_ui_add_class(dot, "feature-dot");
    gtk_widget_set_valign(dot, GTK_ALIGN_START);
    GtkWidget *label = zm_ui_label_new(text, css_class);
    gtk_label_set_line_wrap(GTK_LABEL(label), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(label), 60);
    gtk_widget_set_hexpand(label, TRUE);
    gtk_box_pack_start(GTK_BOX(row), dot, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), label, TRUE, TRUE, 0);
    return row;
}

GtkWidget *zm_ui_page_about_new(ZmUi *ui)
{
    (void)ui;
    GtkWidget *page = zm_ui_box_new(GTK_ORIENTATION_VERTICAL, 16, "page");
    gtk_widget_set_hexpand(page, TRUE);

    /* Hero */
    GtkWidget *hero = zm_ui_box_new(GTK_ORIENTATION_HORIZONTAL, 18, "about-hero");
    GtkWidget *icon = zm_ui_icon_new(72);
    gtk_widget_set_valign(icon, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(hero), icon, FALSE, FALSE, 0);

    GtkWidget *hero_text = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_hexpand(hero_text, TRUE);
    gtk_box_pack_start(GTK_BOX(hero_text), zm_ui_label_new("Black Ops Zombies Manager", "about-title"), FALSE, FALSE, 0);
    char *version = g_strdup_printf("Version %s  ·  config format %d", ZM_VERSION, ZM_CONFIG_VERSION);
    gtk_box_pack_start(GTK_BOX(hero_text), zm_ui_label_new(version, "version-chip"), FALSE, FALSE, 0);
    g_free(version);
    GtkWidget *tagline = zm_ui_label_new(
        "A native GTK 3 launcher and an in-game Dear ImGui mod menu for solo Zombies "
        "on Linux under Wine. Launch maps directly, manage paths and hotkeys, and open "
        "a modded-lobby style menu inside the game.",
        "about-tagline");
    gtk_label_set_line_wrap(GTK_LABEL(tagline), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(tagline), 70);
    gtk_box_pack_start(GTK_BOX(hero_text), tagline, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hero), hero_text, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(page), hero, FALSE, FALSE, 0);

    /* Feature columns */
    GtkWidget *features = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 14);
    GtkWidget *left = zm_ui_box_new(GTK_ORIENTATION_VERTICAL, 8, "panel");
    gtk_box_pack_start(GTK_BOX(left), zm_ui_label_new("LAUNCHER", "section-title"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(left), bullet("Direct launch into Kino der Toten, Five and Dead Ops Arcade", "muted"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(left), bullet("Automatic detection of installed DLC and custom zombie_*.ff maps", "muted"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(left), bullet("One-click injector helper using the same Wine prefix", "muted"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(left), bullet("Developer console toggle (monkeytoy=0) and fullscreen option", "muted"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(left), bullet("Shared INI configuration, logs and CLI verification modes", "muted"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(features), left, TRUE, TRUE, 0);

    GtkWidget *right = zm_ui_box_new(GTK_ORIENTATION_VERTICAL, 8, "panel");
    gtk_box_pack_start(GTK_BOX(right), zm_ui_label_new("IN-GAME MOD MENU", "section-title"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(right), bullet("Modded-lobby layout with Player, Weapons, Zombies, Round, Perks, Teleport, Hotkeys and Settings tabs", "muted"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(right), bullet("Click-to-capture hotkeys saved immediately to config.ini", "muted"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(right), bullet("Console-command actions plus memory-backed cheat modules that report availability honestly", "muted"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(right), bullet("Dear ImGui DX9 overlay rendered inside the D3D9 Present hook", "muted"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(right), bullet("Toast notifications, status header, tooltips and overlay scale/opacity controls", "muted"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(features), right, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(page), features, FALSE, FALSE, 0);

    /* Docs & paths */
    GtkWidget *docs = zm_ui_box_new(GTK_ORIENTATION_VERTICAL, 6, "panel");
    gtk_box_pack_start(GTK_BOX(docs), zm_ui_label_new("DOCUMENTATION", "section-title"), FALSE, FALSE, 0);
    GtkWidget *doc_text = zm_ui_label_new(
        "README.md                              project overview and quick start\n"
        "docs/original-external-reader-plan.md  original external process-memory reader plan\n"
        "docs/architecture.md                   component and data-flow design\n"
        "docs/cheats-and-hotkeys.md             full action and hotkey reference\n"
        "docs/build-and-run.md                  build, install, CLI and troubleshooting\n"
        "docs/offset-research.md                verified offsets and research methodology",
        "mono");
    gtk_label_set_line_wrap(GTK_LABEL(doc_text), TRUE);
    gtk_label_set_selectable(GTK_LABEL(doc_text), TRUE);
    gtk_box_pack_start(GTK_BOX(docs), doc_text, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), docs, FALSE, FALSE, 0);

    /* Disclaimer */
    GtkWidget *disclaimer = zm_ui_label_new(
        "Solo / offline use only. This tool does not connect to Steam, create online lobbies, "
        "or bypass anti-cheat. The injector and overlay run as 32-bit Windows binaries under Wine "
        "and never modify BlackOps.exe or the game's zone files. Use on your own local game install.",
        "disclaimer");
    gtk_label_set_line_wrap(GTK_LABEL(disclaimer), TRUE);
    gtk_box_pack_start(GTK_BOX(page), disclaimer, FALSE, FALSE, 0);

    GtkWidget *footer = zm_ui_label_new(
        "Built with C, GTK 3, Dear ImGui 1.90.9 and MinGW-w64  ·  Project code MIT licensed  ·  Third-party notices in THIRD_PARTY_NOTICES.md",
        "tiny");
    gtk_label_set_line_wrap(GTK_LABEL(footer), TRUE);
    gtk_box_pack_start(GTK_BOX(page), footer, FALSE, FALSE, 0);

    return page;
}
