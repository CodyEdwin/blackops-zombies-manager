/*
 * signatures.hpp - Verified pointer paths and field offsets for the tested
 *                  BlackOps.exe build.
 *
 * IMPORTANT: Never guess offsets. Everything here starts invalid until it is
 * independently verified against the running game (restart + re-check) and
 * recorded in docs/offset-research.md. Cheats consult Profile::valid flags
 * and report "Unavailable" when a path is not configured, rather than writing
 * to random addresses.
 *
 * PointerPath semantics:
 *   addr = main_module_base + offsets[0]
 *   for i = 1 .. count-1:
 *       addr = *(uint32_t*)addr + offsets[i]
 *   result is the final address (no dereference after the last offset).
 *
 * Example (for illustration only, numbers are placeholders):
 *   offsets = { 0x00A1B2C0, 0x10, 0x2C }   // count = 3
 *   ptr = *(base + 0x00A1B2C0); field = *(ptr + 0x10) + 0x2C;
 */
#ifndef ZM_SIGNATURES_HPP
#define ZM_SIGNATURES_HPP

#include <cstdint>

namespace signatures {

struct PointerPath {
    uintptr_t offsets[8] = {};
    int count = 0;

    bool valid() const { return count >= 1 && offsets[0] != 0; }
};

struct Profile {
    bool verified = false;

    /* Local player structure and fields relative to it. */
    PointerPath player;
    uintptr_t   points_offset = 0;    /* int32 points */
    uintptr_t   position_offset = 0;  /* float x,y,z */
    uintptr_t   health_offset = 0;    /* float or int health */
    uintptr_t   round_offset = 0;     /* int round counter (if in player/state) */

    /* Optional direct path to the round counter if it is not player-relative. */
    PointerPath round;

    /* Optional direct path to the zombie entity list manager. */
    PointerPath zombie_manager;
    uintptr_t   zombie_count_offset = 0;
    uintptr_t   zombie_array_offset = 0;
};

/*
 * Return the profile for the currently running BlackOps.exe. The v0.1.0 build
 * ships with no memory-backed offsets enabled yet: research is tracked in
 * docs/offset-research.md. When offsets are verified, fill them here (and
 * update the verified flag) rather than scattering magic numbers through
 * cheat code.
 */
inline Profile detect()
{
    Profile p;
    p.verified = false;
    return p;
}

} /* namespace signatures */

#endif /* ZM_SIGNATURES_HPP */
