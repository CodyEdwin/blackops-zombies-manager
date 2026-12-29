/*
 * jump_boost.hpp - Super jump via a one-shot origin-Z impulse on takeoff.
 *
 * The local playerState struct (static base resolved by MemoryCheats from the
 * player-origin pattern; base 0x01C08B40 on the tested Collection Edition
 * build) stores:
 *   +0x24  float origin[3]     (x, y, z world position; teleport writes this)
 *   +0x30  float velocity[3]   (x, y, z world velocity, units/second)
 *
 * Live experiments showed the engine overwrites velocity[z] from its own
 * movement state within a frame, so scaling vz had no effect on the jump arc.
 * Writing origin[z] does stick (it is the same vector teleport uses), so the
 * boost is applied as a one-shot upward position impulse on the jump takeoff
 * edge: when the player has been standing still on the ground for a few frames
 * (steady origin Z, |vz| ~ 0) and then vz jumps to launch speed (>= 120), the
 * module adds (mult - 1) * ~75 units to origin Z. The natural jump rise (apex
 * above start) measures about 65-76 units on the tested build, so a 2x/3x/4x
 * setting lands roughly 2x/3x/4x as high. The module does nothing while the
 * multiplier is 1.0 and cannot fire while loading or falling (no ground streak).
 */
#ifndef ZM_JUMP_BOOST_HPP
#define ZM_JUMP_BOOST_HPP

#include <cstdint>

class JumpBoost {
public:
    /* Bind the resolved local playerState base (0 = unavailable). */
    void attach(uintptr_t player_state_base);
    bool ready() const { return pstate_ != 0; }

    /* Call once per rendered frame. mult <= 1.0 disables boosting. */
    void apply(double mult);

private:
    static const int kOriginOffset = 0x24;   /* float origin[3] (x, y, z) */
    static const int kVelocityOffset = 0x30; /* float velocity[3] */

    uintptr_t pstate_ = 0;
    float prev_z_ = 0.0f;
    float prev_vz_ = 0.0f;
    bool have_prev_ = false;
    int ground_frames_ = 0;
    uint64_t last_log_ms_ = 0;
};

#endif /* ZM_JUMP_BOOST_HPP */
