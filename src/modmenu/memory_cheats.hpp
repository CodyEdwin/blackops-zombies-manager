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
 *   - Zombie entity controls: direct writes into the live ET_ACTOR entities.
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

    /* ---- Zombie entity controls ---- */
    bool zombie_ready() const { return entity_list_ != 0 && entity_count_ != 0; }
    int kill_all_zombies();      /* health -> 0 for every alive ET_ACTOR */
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

    bool install_ammo_hook();
};

#endif /* ZM_MEMORY_CHEATS_HPP */
