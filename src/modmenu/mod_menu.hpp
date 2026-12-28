/*
 * mod_menu.hpp - Dear ImGui modded-lobby menu for Black Ops Zombies.
 *
 * Tabs: Player, Weapons, Zombies, Round, Perks, Teleport, Hotkeys, Settings.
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

/* Reset the active ImGui style, colors and font scale for cfg.theme /
 * cfg.overlay_scale. Safe to call whenever theme or scale changes. */
void mod_menu_apply_style(const ZMConfig &cfg);

class ModMenu {
public:
    ModMenu(Cheats &cheats, HotkeyManager &hotkeys, ZMConfig &cfg, GameBridge &bridge);

    /* Draw inside an existing ImGui frame. `show_menu` is set false when the
     * window's close button or the controller B button is pressed. */
    void draw(bool &show_menu);

    /* Called by the overlay whenever the menu transitions to open (requests
     * ImGui nav focus and resets controller edge state). */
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

    std::deque<Toast> toasts_;
    std::string hotkey_filter_;
    float teleport_manual_[3] = { 0.0f, 0.0f, 0.0f };

    int main_selected_ = 0;
    int selected_tab_ = -1; /* -1 = top-level lobby list; 0..7 = category submenu */
    bool menu_needs_focus_ = false;
    unsigned short prev_gamepad_buttons_ = 0;
    bool controller_seen_ = false;

    void action(const ActionResult &result);
    void run_console_sequence(const char *label, std::initializer_list<const char *> cmds);
    bool console_ready() const;

    void poll_controller(bool &show_menu);
    void draw_lobby_header(const char *title);
    void draw_main_menu(bool &show_menu);
    void draw_submenu(bool &show_menu);
    void draw_player_tab();
    void draw_weapons_tab();
    void draw_zombies_tab();
    void draw_round_tab();
    void draw_perks_tab();
    void draw_teleport_tab();
    void draw_hotkeys_tab();
    void draw_settings_tab();
    void draw_toasts();

    void section(const char *title);
    void unsupported_note(const char *text);
};

#endif /* ZM_MOD_MENU_HPP */
