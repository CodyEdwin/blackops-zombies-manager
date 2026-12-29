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

/* Shared with the G_Damage hook: scales player damage to zombies only. */
struct DamageMultiplier {
    volatile uint32_t active; /* 0 = pass through, 1 = scale player->zombie hits */
    volatile uint32_t percent;/* 100 = 1.0x, 1000 = 10x, 10000 = 100x */
    volatile uint32_t reserved[2];
};
extern DamageMultiplier g_zm_damage;

/* Shared with the bullet hooks used by Shoot Through Walls:
 *   g_zm_shot_seq        incremented once per player bullet/pellet fired
 *                        (hooks on the engine bullet trace entry points).
 *   g_zm_bullet_hit_seq  incremented once per real player -> zombie G_Damage.
 * The shoot-through bridge compares both counters to detect shots that were
 * stopped by world geometry and applies the bullet damage directly. */
extern volatile uint32_t g_zm_shot_seq;
extern volatile uint32_t g_zm_bullet_hit_seq;
/* Incremented by the G_Damage hook whenever a player hit kills a zombie
 * (health goes from > 0 to <= 0). Drives game-mode kill rewards. */
extern volatile uint32_t g_zm_kill_seq;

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
    /* Base of the local playerState struct (origin at +0x24, velocity at
     * +0x30); 0 until the player-origin pattern resolves. Used by the
     * JumpBoost module for its origin-Z jump impulse. */
    uintptr_t player_state_base() const { return player_state_base_; }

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
    bool damage_hook_ready() const { return damage_hook_ok_; }
    int alive_zombie_count() const;
    int alive_zombie_max_health() const; /* highest max HP among alive actors */
    int kill_all_zombies();      /* lethal G_Damage on every alive ET_ACTOR */
    /* Shoot Through Walls bridge: apply one bullet hit (engine G_Damage) to
     * the ET_ACTOR at entity index `entity_index`. Returns true when the
     * entity was a valid living zombie and the hit was submitted. */
    bool shoot_through_hit(int entity_index, int damage);
    bool shoot_hook_ready() const { return shot_hook_ok_; }
    /* ---- Game mode helpers (player entity = entity 0) ---- */
    bool player_health(int &hp, int &max_hp) const;
    bool heal_player(int amount);
    bool damage_player(int damage);
    int weaken_zombies();        /* health + max health -> 1 */
    void set_zombie_freeze(bool freeze);
    int apply_zombie_freeze();   /* called each frame while freeze is active */
    /* Teleport every living zombie to a ring around the player (72-96 units).
     * Writes the same origin + interpolated-origin fields Freeze pins. Returns
     * the number of zombies moved. */
    int teleport_zombies_to_player();

    /* Nearest alive zombie position (for teleport-to-zombie), offset slightly
     * toward the player so the player does not spawn inside the model. */
    bool nearest_zombie_position(float out[3]) const;

    /* ---- Multipliers (per-frame from the Present hook) ---- */
    /* Scales damage dealt by the player entity to ET_ACTOR zombies via the
     * in-process G_Damage hook. Slider range 1.0x .. 100.0x. */
    void set_damage_multiplier(double mult);
    /* Scales living zombies' max/current health from a per-zombie baseline
     * (1.0x .. 10.0x). Tracks new spawns, keeps changes proportional and
     * respects Weaken Zombies (manual 1 HP is left alone). */
    int apply_zombie_health_multiplier(double mult);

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
    uintptr_t player_state_base_ = 0;  /* local playerState struct base */
    uintptr_t player_origin_addr_ = 0; /* player origin [x,y,z] */
    uintptr_t entity_list_ = 0;
    uintptr_t entity_count_ = 0;
    uintptr_t ammo_site_ = 0;
    void *ammo_trampoline_ = nullptr;
    bool ammo_hook_ok_ = false;
    bool shot_hook_ok_ = false; /* bullet-trace counter hooks installed */
    int shot_hooks_installed_ = 0;

    typedef void (__cdecl *GDamageFn)(void *targ, void *inflictor, void *attacker,
                                      float *dir, float *point, int damage, int dflags,
                                      int mod, int hitloc, int ps_time, int accuracy,
                                      int extra1, int extra2);
    GDamageFn g_damage_ = nullptr;
    GDamageFn damage_orig_ = nullptr;  /* trampoline: original G_Damage prologue + rest */
    bool damage_hook_ok_ = false;

    struct ZombieHealthSlot {
        int index;
        int base_max;    /* unscaled max health of this zombie */
        int written_max; /* last max health written by the multiplier */
        bool manual;     /* Weaken set it to 1 HP; do not rescale while it holds */
        bool used;
    };
    static const int kHealthSlots = 128;
    ZombieHealthSlot health_slots_[128] = {};

    uintptr_t client_ptr() const;
    bool set_player_max_health(int value);
    bool write_perk_bits(uint32_t add_mask, uint32_t clear_mask);

    bool install_ammo_hook();
    bool install_shot_hook();
    bool install_damage_hook();
};

#endif /* ZM_MEMORY_CHEATS_HPP */
