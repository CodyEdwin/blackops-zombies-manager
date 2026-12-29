/*
 * dvar_tunables.hpp - Runtime-resolved engine dvar tunables.
 *
 * Engine "dvars" (console variables) are heap-allocated dvar_t structs with a
 * verified layout on the Collection Edition build:
 *   +0x00 name string pointer      +0x04 default value string pointer
 *   +0x08 hash                     +0x0C flags
 *   +0x10 type (0 int/bool, 1 float, 5 enum/int)
 *   +0x14 padding (0)              +0x18 value (int32 or float bits)
 *
 * Because the structs live in a heap pool (not at static addresses), this
 * module locates each dvar lazily at runtime: it finds the dvar name string in
 * the main module with a byte-pattern scan, then scans committed writable
 * memory for a pointer to that string and validates the struct fields (default
 * string in the module, nonzero hash, matching type, zero padding, plausible
 * value). Unresolved slots simply stay untouched, so unknown builds degrade
 * gracefully instead of writing to guesses.
 *
 * On top of the raw dvar values this module exposes the mod-menu tunables:
 *   - g_speed                  (player speed multiplier 1.0x .. 3.0x)
 *   - player_sprintUnlimited   (Infinite Sprint toggle)
 *   - player_meleeRange / player_bayonetRange (Melee range multiplier 1..5x)
 *   - bg_fallDamageMinHeight / bg_fallDamageMaxHeight (No Fall Damage toggle)
 *   - bg_viewKickScale         (No Recoil toggle)
 *   - anim_disableWeaponSway   (No Weapon Sway toggle)
 *   - r_fog                    (Disable Fog toggle)
 *
 * Each frame the live value is compared with the requested target and only
 * written when different (so engine resets during map load are re-applied).
 * Turning an option off restores the base value captured at resolution time.
 */
#ifndef ZM_DVAR_TUNABLES_HPP
#define ZM_DVAR_TUNABLES_HPP

#include <cstdint>

class DvarTunables {
public:
    /* True once every tunable dvar has been located and validated. */
    bool ready() const { return resolved_; }

    /* Player movement speed multiplier (1.0x .. 3.0x, applied to g_speed). */
    void set_speed_multiplier(double mult);

    /* Per-frame tunables; pass false / 1.0 to restore the captured base. */
    void apply(bool no_fall_damage, bool infinite_sprint, double melee_mult,
               bool no_recoil, bool no_sway, bool no_fog);

private:
    enum Slot {
        kSpeed = 0,
        kSprintUnlimited,
        kMeleeRange,
        kBayonetRange,
        kFallMin,
        kFallMax,
        kViewKick,
        kWeaponSway,
        kRFog,
        kSlotCount,
    };
    struct Def {
        const char *name;
        int type; /* 0 int/bool, 1 float, 5 enum/int */
    };

    void ensure_resolved();
    bool slot_ok(int slot) const { return slot >= 0 && slot < kSlotCount && addrs_[slot] != 0; }
    void write_float_if_needed(int slot, float target);
    void write_int_if_needed(int slot, int target);

    uintptr_t addrs_[kSlotCount] = {};
    float base_f_[kSlotCount] = {};
    int base_i_[kSlotCount] = {};
    bool resolved_ = false;
    bool attempted_ = false;
    uint64_t last_attempt_ms_ = 0;
};

#endif /* ZM_DVAR_TUNABLES_HPP */
