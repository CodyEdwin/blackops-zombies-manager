/*
 * dvar_tunables.hpp - Runtime-resolved engine dvar tunables.
 *
 * Engine "dvars" (console variables) are heap-allocated dvar_t structs with a
 * verified layout on the Collection Edition build:
 *   +0x00 name string pointer      +0x04 default value string pointer
 *   +0x08 hash                     +0x0C flags
 *   +0x10 type (0 int/bool, 1 float, 5 enum/int)
 *   +0x14 flag byte (observed 0 or 1; upper bytes zero)
 *   +0x18 value (int32 or float bits)
 *
 * Because the structs live in a heap pool (not at static addresses), this
 * module locates each dvar lazily at runtime: it finds the dvar name string in
 * the main module with a byte-pattern scan, then scans committed writable
 * memory for a pointer to that string and validates the struct fields (default
 * string in the module, nonzero hash, matching type, plausible value; the
 * +0x14 field is a small flag byte observed as 0 or 1, so only its upper
 * bytes are required to be zero). Unresolved slots simply stay untouched, so
 * unknown builds degrade gracefully instead of writing to guesses.
 *
 * Resolution runs on a dedicated worker thread: scanning all writable memory
 * takes on the order of a second (and can take much longer while the map is
 * loading), so doing it on the render thread froze startup. apply() only
 * kicks off the worker once and returns immediately until it has resolved;
 * some dvars only get registered once the map is loaded, so the worker keeps
 * retrying in the background until every slot is found.
 *
 * On top of the raw dvar values this module exposes the mod-menu tunables:
 *   - g_speed                  (player speed multiplier 1.0x .. 3.0x)
 *   - player_sprintUnlimited   (Infinite Sprint toggle)
 *   - player_sprintSpeedScale  (Sprint speed scale 1.0 .. 3.0, base 1.5)
 *   - player_backSpeedScale    (Backpedal speed scale 0.5 .. 1.5, base 0.7)
 *   - player_strafeSpeedScale  (Strafe speed scale 0.5 .. 1.5, base 0.8)
 *   - player_meleeRange / player_bayonetRange (Melee range multiplier 1..5x)
 *   - player_meleeWidth        (Melee width multiplier 1..5x)
 *   - bg_fallDamageMinHeight / bg_fallDamageMaxHeight (No Fall Damage toggle)
 *   - bg_viewKickScale         (No Recoil toggle)
 *   - anim_disableWeaponSway   (No Weapon Sway toggle)
 *   - cg_fov                   (Field of view slider 55..120, engine default 65)
 *   - cg_thirdPerson / cg_thirdPersonRange (Third-person toggle + range 60..300)
 *   - penetrationCount / _allies / _axis (Shoot Through Walls toggle, raised
 *     from base 0..2 to the registered max 5 while enabled)
 *   - r_fog                    (Disable Fog toggle)
 *
 * Each frame the live value is compared with the requested target and only
 * written when different (so engine resets during map load are re-applied).
 * Turning an option off restores the base value captured at resolution time.
 */
#ifndef ZM_DVAR_TUNABLES_HPP
#define ZM_DVAR_TUNABLES_HPP

#include <atomic>
#include <cstdint>
#include <string>

/* Desired values for every dvar-backed mod-menu option. The overlay fills this
 * from ZMConfig every frame; DvarTunables writes only values that differ from
 * the captured engine base so toggles cleanly restore the original setting. */
struct DvarTunableState {
    /* [weapons] */
    bool shoot_through_walls = false; /* boost bullet penetration dvars */
    /* [player] movement / weapon */
    bool no_fall_damage = false;
    bool infinite_sprint = false;
    double melee_mult = 1.0;       /* 1.0 .. 5.0: melee + bayonet reach */
    double melee_width_mult = 1.0; /* 1.0 .. 5.0: player_meleeWidth */
    bool no_recoil = false;
    bool no_sway = false;
    bool no_fog = false;
    /* [player] movement speed scales (absolute dvar values; defaults shown) */
    double sprint_speed_scale = 1.5; /* 1.0 .. 3.0 (player_sprintSpeedScale) */
    double back_speed_scale = 0.7;   /* 0.5 .. 1.5 (player_backSpeedScale) */
    double strafe_speed_scale = 0.8; /* 0.5 .. 1.5 (player_strafeSpeedScale) */
    /* [camera] */
    double fov = 65.0;                 /* 55 .. 120 degrees (base 65) */
    bool third_person = false;
    double third_person_range = 120.0; /* 60 .. 300 units (base 120) */
};

class DvarTunables {
public:
    /* True once every tunable dvar has been located and validated. */
    bool ready() const { return resolved_.load(std::memory_order_acquire); }

    /* Kick off the background resolver now (called at overlay init so dvars
     * are already resolved before the player toggles anything mid-match). */
    void start_resolving();

    /* Pause the resolver's memory scan for `ms` milliseconds. Called right
     * before map/restart console commands: scanning the heap from a worker
     * thread while the engine tears down and rebuilds the level can freeze
     * the game, so the resolver backs off until the load has finished. */
    void pause_scan(unsigned long ms);

    /* Player movement speed multiplier (1.0x .. 3.0x, applied to g_speed). */
    void set_speed_multiplier(double mult);

    /* Per-frame tunables; pass defaults to restore the captured base values. */
    void apply(const DvarTunableState &state);

    /* Read-only diagnostics for the snapshot/status overlay: every resolved
     * dvar with its live value, and one integer dvar by name (-9999 if
     * unresolved/unknown). */
    std::string live_values() const;
    int live_int(const char *name) const;

private:
    enum Slot {
        kSpeed = 0,
        kSprintUnlimited,
        kMeleeRange,
        kBayonetRange,
        kMeleeWidth,
        kFallMin,
        kFallMax,
        kViewKick,
        kWeaponSway,
        kSprintSpeed,
        kBackSpeed,
        kStrafeSpeed,
        kCgFov,
        kThirdPerson,
        kThirdPersonRange,
        kPenCount,
        kPenCountAllies,
        kPenCountAxis,
        kRFog,
        kSlotCount,
    };

    /* Start the background resolver thread exactly once. Non-blocking. */
    void ensure_resolving();
    static unsigned long __stdcall thread_entry(void *self);
    void resolve_loop();

    bool slot_ok(int slot) const { return slot >= 0 && slot < kSlotCount && addrs_[slot] != 0; }
    void write_float_if_needed(int slot, float target);
    void write_int_if_needed(int slot, int target);

    uintptr_t addrs_[kSlotCount] = {};
    float base_f_[kSlotCount] = {};
    int base_i_[kSlotCount] = {};
    std::atomic<bool> resolved_{false};
    std::atomic<bool> started_{false};
};

#endif /* ZM_DVAR_TUNABLES_HPP */
