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
     * window's close button is clicked. */
    void draw(bool &show_menu);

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

    void action(const ActionResult &result);
    void run_console_sequence(const char *label, std::initializer_list<const char *> cmds);
    bool console_ready() const;

    bool draw_header();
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
