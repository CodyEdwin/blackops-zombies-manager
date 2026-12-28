/*
 * memory_cheats.hpp - Verified in-process memory actions for single-player
 * Black Ops Zombies (Collection Edition build).
 *
 * Every address is resolved by a unique byte-pattern scan at runtime; if a
 * pattern is missing on an unknown build the corresponding feature reports
 * unavailable instead of writing to a guessed address.
 *
 * Verified actions:
 *   - Points: pointer variable from the money save pattern; value at
 *     player_ptr + 0xA0.
 *   - Teleport / position: player origin vector at local-player-state + 0x24.
 *   - Unlimited ammo / magazine size: 5-byte hook over the ammo decrement
 *     clamp at VA 0x00697A0E; while active it stores the configured round
 *     count into the clip field [eax+4] and returns.
 *   - Perks: the engine's own script methods `setperk`/`hasperk` store two
 *     bits per perk in the local client struct at +0x4FC and +0x1B64
 *     (verified by disassembling the `setperk` handler at 0x007D8FF0 and its
 *     specialty table lookup at 0x00584480). Juggernog also raises the
 *     player's max health (entity +0x184/+0x188, client +0x1AC0) and
 *     Deadshot sets client flag bit 12, matching the script `give_perk`.
 *   - Zombie entity controls: Kill All deals lethal engine damage through
 *     G_Damage (0x005405C0) so zombie death events, the kill counter and
 *     round progression all run normally; Weaken lowers health; Freeze pins
 *     the origin copies every frame.
 */
#ifndef ZM_MEMORY_CHEATS_HPP
#define ZM_MEMORY_CHEATS_HPP

#include <windows.h>
#include <cstdint>

/* Shared with the injected ammo hook trampoline. */
struct AmmoOverride {
    volatile uint32_t active; /* 0 = pass through, 1 = write value after use */
    volatile uint32_t value;  /* rounds left in the clip after each shot */
    volatile uint32_t reserved[2];
};
extern AmmoOverride g_zm_ammo;

class MemoryCheats {
public:
    bool resolve();
    bool resolved() const { return points_ready_ || position_ready_ || ammo_ready_; }

    /* ---- Points (HUD points, solo) ---- */
    bool points_ready() const { return money_ptr_var_ != 0; }
    bool read_points(int &out) const;
    bool write_points(int value);
    bool add_points(int delta);

    /* ---- Player origin (teleport / save slots) ---- */
    bool position_ready() const { return player_origin_addr_ != 0; }
    bool read_position(float out[3]) const;
    bool write_position(const float pos[3]);

    /* ---- Unlimited ammo / magazine size override ---- */
    bool ammo_ready() const { return ammo_hook_ok_; }
    void set_ammo_override(bool active, int clip_value);

    /* ---- Perks (menu order matches Cheats::kPerks) ---- */
    static int perk_count();
    bool perks_ready() const;
    bool has_perk(int menu_index) const;
    bool grant_perk(int menu_index);   /* applies bits + side effects */
    int grant_all_perks();             /* returns number successfully set */
    bool remove_all_perks();           /* clears our 8 perks + resets health */

    /* ---- Zombie entity controls ---- */
    bool zombie_ready() const { return entity_list_ != 0 && entity_count_ != 0; }
    bool kill_ready() const { return zombie_ready() && g_damage_ != nullptr; }
    int alive_zombie_count() const;
    int alive_zombie_max_health() const; /* highest max HP among alive actors */
    int kill_all_zombies();      /* lethal G_Damage on every alive ET_ACTOR */
    int weaken_zombies();        /* health + max health -> 1 */
    void set_zombie_freeze(bool freeze);
    int apply_zombie_freeze();   /* called each frame while freeze is active */
    int teleport_zombies_to_player();

private:
    bool points_ready_ = false;
    bool position_ready_ = false;
    bool ammo_ready_ = false;

    struct FrozenZombie {
        int index;
        float feet[3];
    };
    FrozenZombie frozen_[64] = {};
    int frozen_count_ = 0;
    bool freeze_active_ = false;

    uintptr_t money_ptr_var_ = 0;      /* static pointer -> player save data */
    uintptr_t player_origin_addr_ = 0; /* player origin [x,y,z] */
    uintptr_t entity_list_ = 0;
    uintptr_t entity_count_ = 0;

    uintptr_t ammo_site_ = 0;
    void *ammo_trampoline_ = nullptr;
    bool ammo_hook_ok_ = false;

    typedef void (__cdecl *GDamageFn)(void *targ, void *inflictor, void *attacker,
                                      float *dir, float *point, int damage, int dflags,
                                      int mod, int hitloc, int ps_time, int accuracy,
                                      int extra1, int extra2);
    GDamageFn g_damage_ = nullptr;

    uintptr_t client_ptr() const;
    bool set_player_max_health(int value);
    bool write_perk_bits(uint32_t add_mask, uint32_t clear_mask);

    bool install_ammo_hook();
};

#endif /* ZM_MEMORY_CHEATS_HPP */
