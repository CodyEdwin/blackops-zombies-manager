/*
 * cheats.hpp - Modular solo/offline cheat suite for the in-game mod menu.
 *
 * Every operation returns ActionResult so the UI and hotkey dispatcher can
 * present truthful feedback ("Unavailable: ...") instead of silently failing.
 * Console-backed actions use GameBridge's developer-console bridge; memory
 * actions use GameBridge's verified profile paths.
 */
#ifndef ZM_CHEATS_HPP
#define ZM_CHEATS_HPP

#include <string>
#include "zm_actions.h"
#include "config.hpp"
#include "game_bridge.hpp"
#include "hotkeys.hpp"
#include "world.hpp"

struct WeaponOption {
    const char *label;        /* display name */
    const char *id;           /* BO1 Zombies script weapon id */
    const char *upgraded_id;  /* Pack-a-Punch id used by "give upgraded" */
};

class Cheats {
public:
    explicit Cheats(GameBridge *bridge);

    /* Hotkey dispatcher entry (called for every action except toggle_menu). */
    ActionResult execute_hotkey(ZmActionId id);

    /* Per-frame round-finishing state machine, called from the Present hook.
     * Next Round clears the current wave (including late spawns of the same
     * round) and stops as soon as the following round's zombies appear. */
    void tick_finish_round();

    /* Per-frame triggerbot: fires a short +attack/-attack tap when the
     * crosshair rests on a zombie after the configured delay/chance roll. */
    void tick_triggerbot(const WorldState &world, const ZMConfig &cfg, bool menu_open);

    /* Per-frame Shoot Through Walls bridge: watches the bullet hooks; when a
     * shot was fired with the crosshair on a zombie but no real player->
     * zombie damage arrived shortly after (the bullet was stopped by world
     * geometry), the bullet's damage is applied directly through G_Damage. */
    void tick_shoot_through_walls(const WorldState &world, const ZMConfig &cfg,
                                  bool menu_open);

    /* Console-backed actions. */
    ActionResult toggle_god();
    ActionResult toggle_noclip();
    ActionResult max_ammo();
    ActionResult quick_restart();
    ActionResult console_command(const std::string &command);

    /* Memory-backed actions. */
    ActionResult add_points(int delta);
    ActionResult set_points(int value);
    ActionResult read_points(int &out) const;
    ActionResult next_round();
    ActionResult give_weapon(const std::string &weapon_id, bool upgraded);
    ActionResult all_perks();
    ActionResult grant_perk(const char *name);
    ActionResult kill_zombies();
    ActionResult toggle_freeze_zombies();
    ActionResult weaken_zombies();
    ActionResult remove_perks();

    /* Power-up style actions (direct engine effects, not entity spawns). */
    ActionResult powerup_nuke();      /* Kill All + 400 points */
    ActionResult powerup_max_ammo();  /* console give ammo */
    ActionResult toggle_instakill();  /* 30 s of x100 damage on player hits */
    bool instakill_active();          /* true while the 30 s window is open */
    ActionResult save_position(int slot);
    ActionResult teleport_to_slot(int slot);
    ActionResult teleport_to_zombie();
    ActionResult group_zombies();

    /* Public UI state (edited directly by mod_menu.cpp widgets). */
    bool god_on = false;
    bool noclip_on = false;
    bool freeze_zombies_on = false;
    bool stop_spawning_on = false;
    bool unlimited_sprint_on = false;
    float speed_multiplier = 1.0f;
    float zombie_health_multiplier = 1.0f;
    float zombie_damage_multiplier = 1.0f;
    bool perk_active[8] = {};
    bool teleport_saved[3] = {};
    float teleport_pos[3][3] = {};
    int selected_weapon = 0;
    int teleport_slot = 0;
    int points_input = 5000;
    std::string custom_weapon_id = "m1911_zm";
    std::string console_input;

    static const WeaponOption *weapons(int &count);
    static int perk_count();
    static const char *perk_name(int index);

    /* Whether the selected optional feature currently has verified memory
     * support (used for badges and disabled states in the UI). */
    bool points_supported() const;
    bool round_supported() const;
    bool position_supported() const;
    bool perks_supported() const;
    bool console_supported() const;

private:
    GameBridge *bridge_ = nullptr;
    bool perks_granted_ = false;
    bool finish_round_pending_ = false;
    unsigned long finish_started_ms_ = 0;
    unsigned long finish_empty_since_ms_ = 0;
    int finish_baseline_hp_ = 0;
    bool trigger_firing_ = false;
    unsigned long trigger_seen_since_ms_ = 0;
    unsigned long trigger_release_at_ms_ = 0;
    unsigned long trigger_cooldown_until_ms_ = 0;
    int burst_remaining_ = 0; /* taps still to fire in the current triggerbot burst */
    bool instakill_on_ = false;
    unsigned long instakill_until_ms_ = 0;

    /* Shoot Through Walls bridge state. */
    static constexpr int kGhostMax = 8;
    struct GhostShot {
        int entity_index;
        unsigned long due_ms;
        bool used;
    };
    GhostShot ghost_shots_[kGhostMax] = {};
    uint32_t last_shot_seq_ = 0;
    uint32_t last_hit_seq_ = 0;
    bool ghost_seq_init_ = false;
    int ghost_hits_applied_ = 0;
    unsigned long ghost_last_log_ms_ = 0;

    ActionResult unavailable(const char *feature) const;
};

#endif /* ZM_CHEATS_HPP */
