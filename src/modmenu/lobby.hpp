/*
 * lobby.hpp - "BLACK OPS ZOMBIES" in-game main menu.
 *
 * This is the Zombies-only front end of the mod: when the game boots to the
 * stock singleplayer/multiplayer frontend, the overlay covers it with a
 * full-screen BLACK OPS ZOMBIES lobby where the player picks a map and
 * starts it in-game (the `map <id>` console command), without any external
 * launcher or map automation.
 *
 * State machine (driven by the overlay every frame):
 *   kBoot     the game is still starting; the lobby is already on screen and
 *             a single Space tap dismisses the stock "press any key" intro
 *             so the frontend finishes loading behind the overlay.
 *   kLobby    the lobby is interactive. Picking a map submits `map <id>`.
 *   kLoading  a map command was submitted; wait until the engine reports
 *             cl_ingame = 1, then switch to kInMatch (30 s timeout -> kLobby).
 *   kInMatch  normal gameplay. When the engine leaves the match (Game Over,
 *             Quit to menu, ...) and cl_ingame stays 0 for a moment, the
 *             lobby comes back as the game's only menu.
 *
 * Game modes: the list currently has one entry (Standard Survival). Extra
 * modes are added to kModes and applied when a map is launched.
 */
#ifndef ZM_LOBBY_HPP
#define ZM_LOBBY_HPP

#include <windows.h>

#include "config.hpp"
#include "game_bridge.hpp"

class LobbyMenu {
public:
    enum Phase {
        kBoot = 0,   /* game starting; lobby drawn, intro Space not sent yet */
        kLobby = 1,  /* lobby interactive */
        kLoading = 2,/* map command submitted, waiting for cl_ingame = 1 */
        kInMatch = 3 /* normal gameplay */
    };

    struct MapEntry {
        const char *id;   /* BO1 Zombies map command id */
        const char *name; /* display name */
        const char *tag;  /* BASE / DLC pack */
        const char *desc; /* one-line description */
    };

    static int map_count();
    static const MapEntry &map(int index);

    /* Feed the engine's in-match flag and advance the state machine.
     * `cl_ingame` comes from the engine dvar (see overlay read_cl_ingame). */
    void update(GameBridge &bridge, bool cl_ingame);

    /* True while the lobby is on screen (boot or interactive lobby). */
    bool visible() const { return phase_ == kBoot || phase_ == kLobby; }
    /* True while the lobby should receive input (keyboard/mouse capture). */
    bool input_active() const { return visible(); }
    /* True once the intro tap was sent and map launches are allowed. */
    bool ready() const;

    Phase phase() const { return phase_; }
    int selected() const { return selected_; }
    /* Currently selected game mode index (into game_modes::count()). */
    int mode() const { return mode_; }

    /* Draw the full-screen lobby inside the current ImGui frame. When
     * `mod_menu_open` is true the lobby is rendered as a passive backdrop
     * (the mod menu on top owns the input). */
    void draw(GameBridge &bridge, ZMConfig &cfg, bool mod_menu_open,
              bool &open_mod_menu, bool &quit_game);

private:
    Phase phase_ = kBoot;
    DWORD boot_ms_ = 0;       /* first update tick */
    bool intro_sent_ = false; /* Space tap already sent */
    DWORD ready_ms_ = 0;      /* interactive lobby start (after the tap) */
    DWORD loading_ms_ = 0;    /* when the map command was submitted */
    DWORD left_game_ms_ = 0;  /* when cl_ingame dropped to 0 in kInMatch */
    int selected_ = 0;
    int mode_ = 0;
    /* Hover selection only starts after the pointer really moves, so the
     * cursor position at lobby open (Wine recentres it) cannot steal the
     * default selection. */
    bool mouse_pos_valid_ = false;
    bool mouse_moved_ = false;
    float mouse_last_x_ = 0.0f;
    float mouse_last_y_ = 0.0f;

    void arm_mouse();
    void launch_map(GameBridge &bridge, int index);
};

#endif /* ZM_LOBBY_HPP */
