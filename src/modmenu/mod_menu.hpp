/*
 * mod_menu.hpp - Dear ImGui modded-lobby menu for Black Ops Zombies.
 *
 * Layout mirrors the classic EnCoReV8 BO1 modded-lobby menu: a translucent
 * right-side panel with a red header bar and a centered list; selecting an
 * item opens a submenu in the same style. Categories: Player, Weapons,
 * Zombies, Round, Perks, Teleport, Camera, Aimbot, ESP, Hotkeys, Settings.
 * All gameplay actions delegate to Cheats; hotkey editing delegates to
 * HotkeyManager; configuration is stored in the shared INI file.
 */
#ifndef ZM_MOD_MENU_HPP
#define ZM_MOD_MENU_HPP

#include <deque>
#include <initializer_list>
#include <string>

#include "cheats.hpp"
#include "config.hpp"
#include "game_bridge.hpp"
#include "hotkeys.hpp"

class Aimbot;

/* Reset the active ImGui style, colors and font scale for cfg.theme /
 * cfg.overlay_scale. Safe to call whenever theme or scale changes. */
void mod_menu_apply_style(const ZMConfig &cfg);

class ModMenu {
public:
    ModMenu(Cheats &cheats, HotkeyManager &hotkeys, ZMConfig &cfg, GameBridge &bridge,
            const Aimbot *aimbot = nullptr);

    /* Draw inside an existing ImGui frame. `show_menu` is set false when the
     * window's close button, controller B on the main list, or Escape on the
     * main list closes the lobby. */
    void draw(bool &show_menu);

    /* Called by the overlay whenever the menu transitions to open (requests
     * ImGui nav focus, resets the lobby to the main list and clears edge
     * detection state for the controller). */
    void on_menu_opened();

    /* Queue a toast notification (success green / error red). */
    void notify(const std::string &message, bool error = false);

private:
    struct Toast {
        std::string message;
        bool error;
        double expire_at;
    };

    Cheats &cheats_;
    HotkeyManager &hotkeys_;
    ZMConfig &cfg_;
    GameBridge &bridge_;
    const Aimbot *aimbot_ = nullptr;

    std::deque<Toast> toasts_;
    std::string hotkey_filter_;
    float teleport_manual_[3] = { 0.0f, 0.0f, 0.0f };

    int main_selected_ = 0;
    int selected_tab_ = -1; /* -1 = top-level lobby list; 0..7 = category submenu */
    bool menu_needs_focus_ = false;
    bool submenu_focus_first_ = false;
    /* Hover selection is ignored until the pointer actually moves after the
     * lobby opens, so a pointer that lands over the panel on open (Wine
     * recentres it when releasing the cursor) does not steal the selection. */
    bool mouse_moved_ = false;
    bool mouse_pos_valid_ = false;
    double menu_open_time_ = 0.0;
    float mouse_last_x_ = 0.0f;
    float mouse_last_y_ = 0.0f;
    unsigned short prev_gamepad_buttons_ = 0;
    bool controller_seen_ = false;

    /* Layout scale derived from the display height and cfg_.overlay_scale. */
    float ui_scale() const;
    /* Usable width for full-width form controls inside an indented block. */
    float form_avail() const;

    void action(const ActionResult &result);
    void run_console_sequence(const char *label, std::initializer_list<const char *> cmds);
    bool console_ready() const;

    void poll_controller(bool &show_menu);
    void draw_lobby_header(const char *title);
    void draw_main_menu(bool &show_menu);
    void draw_submenu(bool &show_menu);

    /* One centered, full-width, reference-style list row. Returns true when
     * clicked/activated. `dim` renders unavailable/inactive rows dimmer
     * without disabling them (so clicking still explains the limitation);
     * `selected` keeps the red bar on the row (slot pickers). */
    bool lobby_row(const char *label, bool enabled = true, bool dim = false,
                   bool selected = false);

    void draw_player_tab();
    void draw_weapons_tab();
    void draw_zombies_tab();
    void draw_round_tab();
    void draw_perks_tab();
    void draw_teleport_tab();
    void draw_camera_tab();
    void draw_aimbot_tab();
    void draw_esp_tab();
    void draw_hotkeys_tab();
    void draw_settings_tab();
    void draw_toasts();

    void note(const char *text, bool warning = false);
};

#endif /* ZM_MOD_MENU_HPP */
