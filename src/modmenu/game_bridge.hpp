/*
 * game_bridge.hpp - Bridge between overlay features and the game engine.
 *
 * Console-backed operations call the engine's Cbuf_AddText function directly
 * (resolved by byte-pattern scan, verified against the tested BlackOps.exe
 * build). Memory-backed operations resolve verified pointer paths from
 * signatures.hpp; when a path is not verified they return an explicit error
 * instead of touching memory blindly.
 */
#ifndef ZM_GAME_BRIDGE_HPP
#define ZM_GAME_BRIDGE_HPP

#include <windows.h>
#include <cstdint>
#include <string>

#include "config.hpp"
#include "dvar_tunables.hpp"
#include "jump_boost.hpp"
#include "memory_cheats.hpp"
#include "signatures.hpp"

struct ActionResult {
    bool ok = false;
    std::string message;
};

class GameBridge {
public:
    void init(ZMConfig *cfg, HWND hwnd);
    void set_window(HWND hwnd);
    HWND window() const { return hwnd_; }

    /* Submit a console command to the engine command buffer. When ensure_cheats
     * is true (default) sv_cheats 1 is submitted once before the first cheat
     * command; UI control commands such as "pause" pass false. */
    ActionResult execute_console(const std::string &command, bool ensure_cheats = true);
    bool console_available() const;
    bool console_resolved() const { return cbuf_addtext_ != nullptr; }

    /* Send one virtual-key tap (key down + up) to the focused game window.
     * Used only to dismiss the frontend intro screen for auto map starts. */
    void send_key_tap(unsigned short vk);

    /* Memory-backed queries. All return false when the build profile has no
     * verified path for the requested field. */
    bool points_available() const;
    bool read_points(int &out) const;
    bool write_points(int value);

    bool round_available() const;
    bool read_round(int &out) const;
    bool write_round(int value);

    bool position_available() const;
    bool read_position(float out[3]) const;
    bool write_position(const float pos[3]);

    /* Verified Collection Edition memory actions (see memory_cheats.hpp). */
    MemoryCheats &memory() { return memory_; }
    const MemoryCheats &memory() const { return memory_; }
    void set_ammo_override(bool active, int clip_value)
    {
        memory_.set_ammo_override(active, clip_value);
    }
    bool kill_all_available() const { return memory_.kill_ready(); }
    bool damage_hook_ready() const { return memory_.damage_hook_ready(); }
    void set_damage_multiplier(double mult) { memory_.set_damage_multiplier(mult); }
    int apply_zombie_health_multiplier(double mult)
    {
        return memory_.apply_zombie_health_multiplier(mult);
    }
    int alive_zombie_count() const { return memory_.alive_zombie_count(); }
    int alive_zombie_max_health() const { return memory_.alive_zombie_max_health(); }
    int kill_all_zombies() { return memory_.kill_all_zombies(); }
    int weaken_zombies() { return memory_.weaken_zombies(); }
    bool player_health(int &hp, int &max_hp) const { return memory_.player_health(hp, max_hp); }
    bool heal_player(int amount) { return memory_.heal_player(amount); }
    bool damage_player(int damage) { return memory_.damage_player(damage); }
    bool shoot_hook_ready() const { return memory_.shoot_hook_ready(); }
    bool shoot_through_hit(int entity_index, int damage)
    {
        return memory_.shoot_through_hit(entity_index, damage);
    }
    void set_zombie_freeze(bool freeze) { memory_.set_zombie_freeze(freeze); }
    int apply_zombie_freeze() { return memory_.apply_zombie_freeze(); }

    /* Engine dvar tunables (runtime-resolved in DvarTunables): g_speed,
     * fall damage, sprint, melee range/width, recoil, weapon sway, camera
     * FOV / third person and r_fog. */
    DvarTunables &tunables() { return tunables_; }
    const DvarTunables &tunables() const { return tunables_; }
    void set_speed_multiplier(double mult) { tunables_.set_speed_multiplier(mult); }
    void apply_dvar_tunables(const DvarTunableState &state) { tunables_.apply(state); }

    /* Super jump: scales the local playerState vertical launch velocity once
     * per natural jump (see jump_boost.hpp). */
    JumpBoost &jump_boost() { return jump_boost_; }
    const JumpBoost &jump_boost() const { return jump_boost_; }
    bool nearest_zombie_position(float out[3]) const
    {
        return memory_.nearest_zombie_position(out);
    }
    int teleport_zombies_to_player() { return memory_.teleport_zombies_to_player(); }

    /* Verified perk bits on the local client (same storage the engine's
     * setperk / hasperk script methods use). */
    bool perks_available() const { return memory_.perks_ready(); }
    bool has_perk(int menu_index) const { return memory_.has_perk(menu_index); }
    bool grant_perk(int menu_index) { return memory_.grant_perk(menu_index); }
    int grant_all_perks() { return memory_.grant_all_perks(); }
    bool remove_all_perks() { return memory_.remove_all_perks(); }

private:
    using CbufAddTextFn = void (__cdecl *)(int local_client, const char *text);

    ZMConfig *cfg_ = nullptr;
    HWND hwnd_ = nullptr;
    signatures::Profile profile_;
    MemoryCheats memory_;
    DvarTunables tunables_;
    JumpBoost jump_boost_;
    CbufAddTextFn cbuf_addtext_ = nullptr;
    bool sv_cheats_enabled_ = false;

    uintptr_t resolve_path(const signatures::PointerPath &path) const;
    bool can_use_points() const;
};

#endif /* ZM_GAME_BRIDGE_HPP */
