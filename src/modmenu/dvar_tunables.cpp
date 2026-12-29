/*
 * dvar_tunables.cpp - Runtime-resolved engine dvar tunables.
 */
#include "dvar_tunables.hpp"

#include "log.hpp"
#include "memory.hpp"

#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {

struct TuneDef {
    const char *name;
    int type; /* 0 int/bool, 1 float, 5 enum/int */
    int slot;
};

bool module_range(uint32_t v)
{
    /* Main module image (Collection Edition base 0x400000, .rdata ends before
     * 0xBDF000). Default value strings and dvar name strings live here. */
    return v >= 0x400000u && v < 0xBDF000u;
}

bool value_ok(int slot, int type, int32_t iv, float fv)
{
    switch (slot) {
    case 0: /* g_speed */
        return type == 5 && iv >= 1 && iv <= 10000;
    case 1: /* player_sprintUnlimited */
    case 7: /* anim_disableWeaponSway */
    case 8: /* r_fog */
        return type == 0 && iv >= 0 && iv <= 1;
    case 2: /* player_meleeRange */
    case 3: /* player_bayonetRange */
        return type == 1 && std::isfinite(fv) && fv >= 1.0f && fv < 10000.0f;
    case 4: /* bg_fallDamageMinHeight */
    case 5: /* bg_fallDamageMaxHeight */
        return type == 1 && std::isfinite(fv) && fv >= 1.0f && fv < 10000000.0f;
    case 6: /* bg_viewKickScale */
        return type == 1 && std::isfinite(fv) && fv >= 0.0f && fv < 100.0f;
    default:
        return false;
    }
}

} /* namespace */

void DvarTunables::ensure_resolved()
{
    if (resolved_) {
        return;
    }
    const uint64_t now = GetTickCount64();
    if (attempted_ && now - last_attempt_ms_ < 3000) {
        return; /* throttle retries while the game is still initialising */
    }
    attempted_ = true;
    last_attempt_ms_ = now;

    static const TuneDef defs[kSlotCount] = {
        { "g_speed", 5, kSpeed },
        { "player_sprintUnlimited", 0, kSprintUnlimited },
        { "player_meleeRange", 1, kMeleeRange },
        { "player_bayonetRange", 1, kBayonetRange },
        { "bg_fallDamageMinHeight", 1, kFallMin },
        { "bg_fallDamageMaxHeight", 1, kFallMax },
        { "bg_viewKickScale", 1, kViewKick },
        { "anim_disableWeaponSway", 0, kWeaponSway },
        { "r_fog", 0, kRFog },
    };

    /* 1. Locate each dvar name string inside the main module. */
    uintptr_t name_vas[kSlotCount] = {};
    for (int s = 0; s < kSlotCount; ++s) {
        if (addrs_[s] != 0) {
            continue;
        }
        char pat[160];
        size_t o = 0;
        for (const char *p = defs[s].name; *p != '\0' && o + 4 < sizeof(pat); ++p) {
            o += (size_t)std::snprintf(pat + o, sizeof(pat) - o, "%02X ",
                                       (unsigned char)*p);
        }
        std::snprintf(pat + o, sizeof(pat) - o, "00");
        name_vas[s] = mem::pattern_scan(pat);
    }

    /* 2. Scan committed writable memory for a pointer to a name string. The
     *    candidate dvar_t is validated field by field before acceptance. */
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    uintptr_t cursor = (uintptr_t)si.lpMinimumApplicationAddress;
    const uintptr_t limit = (uintptr_t)si.lpMaximumApplicationAddress;
    while (cursor < limit) {
        MEMORY_BASIC_INFORMATION mbi;
        if (VirtualQuery((LPCVOID)cursor, &mbi, sizeof(mbi)) == 0) {
            break;
        }
        const uintptr_t base = (uintptr_t)mbi.BaseAddress;
        const uintptr_t end = base + mbi.RegionSize;
        const DWORD prot = mbi.Protect;
        const bool writable = (prot & (PAGE_READWRITE | PAGE_WRITECOPY |
                                       PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) != 0;
        if (mbi.State == MEM_COMMIT && writable && (prot & PAGE_GUARD) == 0 &&
            mbi.RegionSize >= 4 && mbi.RegionSize <= 0x20000000u) {
            const uint32_t *p = reinterpret_cast<const uint32_t *>(base);
            const size_t dwords = (size_t)mbi.RegionSize / 4;
            for (size_t k = 0; k < dwords; ++k) {
                const uint32_t v = p[k];
                if (!module_range(v)) {
                    continue;
                }
                for (int s = 0; s < kSlotCount; ++s) {
                    if (addrs_[s] != 0 || name_vas[s] == 0 || (uintptr_t)v != name_vas[s]) {
                        continue;
                    }
                    const uintptr_t cand = base + k * 4;
                    uint32_t defstr = 0, hash = 0, flags = 0, type = 0, pad = 0;
                    if (!mem::read(cand + 4, defstr) || !mem::read(cand + 8, hash) ||
                        !mem::read(cand + 0xC, flags) || !mem::read(cand + 0x10, type) ||
                        !mem::read(cand + 0x14, pad)) {
                        continue;
                    }
                    (void)flags;
                    if ((int)type != defs[s].type || pad != 0 || hash == 0 ||
                        !module_range(defstr)) {
                        continue;
                    }
                    if (defs[s].type == 1) {
                        float fv = 0.0f;
                        if (!mem::read(cand + 0x18, fv) ||
                            !value_ok(s, 1, 0, fv)) {
                            continue;
                        }
                        addrs_[s] = cand;
                        base_f_[s] = fv;
                    } else {
                        int32_t iv = 0;
                        if (!mem::read(cand + 0x18, iv) ||
                            !value_ok(s, defs[s].type, iv, 0.0f)) {
                            continue;
                        }
                        addrs_[s] = cand;
                        base_i_[s] = (int)iv;
                    }
                    break;
                }
            }
        }
        if (end <= cursor) {
            break;
        }
        cursor = end;
    }

    bool all = true;
    for (int s = 0; s < kSlotCount; ++s) {
        if (addrs_[s] == 0) {
            all = false;
        }
    }
    resolved_ = all;
    if (all) {
        ZM_LOG_INFO("Tunables: dvars resolved (speed=%d melee=%.1f bayonet=%.1f fall=%.0f/%.0f kick=%.2f fog=%d)",
                    base_i_[kSpeed], base_f_[kMeleeRange], base_f_[kBayonetRange],
                    base_f_[kFallMin], base_f_[kFallMax], base_f_[kViewKick],
                    base_i_[kRFog]);
    } else {
        ZM_LOG_WARN("Tunables: dvar resolution incomplete; retrying");
    }
}

void DvarTunables::write_float_if_needed(int slot, float target)
{
    if (!slot_ok(slot) || !std::isfinite(target)) {
        return;
    }
    float cur = 0.0f;
    if (mem::read(addrs_[slot] + 0x18, cur) && cur == target) {
        return;
    }
    (void)mem::write(addrs_[slot] + 0x18, target);
}

void DvarTunables::write_int_if_needed(int slot, int target)
{
    if (!slot_ok(slot)) {
        return;
    }
    int32_t cur = 0;
    if (mem::read(addrs_[slot] + 0x18, cur) && cur == target) {
        return;
    }
    int32_t value = target;
    (void)mem::write(addrs_[slot] + 0x18, value);
}

void DvarTunables::set_speed_multiplier(double mult)
{
    if (mult < 1.0) {
        mult = 1.0;
    }
    if (mult > 3.0) {
        mult = 3.0;
    }
    const bool any = mult > 1.001;
    if (!any && !resolved_) {
        return; /* nothing requested and nothing to restore */
    }
    if (!resolved_) {
        ensure_resolved();
    }
    if (!resolved_) {
        return;
    }
    const int base = base_i_[kSpeed];
    int target = (int)((double)base * mult + 0.5);
    if (target < 1) {
        target = 1;
    }
    if (target > base * 3) {
        target = base * 3;
    }
    write_int_if_needed(kSpeed, target);
}

void DvarTunables::apply(bool no_fall_damage, bool infinite_sprint, double melee_mult,
                         bool no_recoil, bool no_sway, bool no_fog)
{
    if (melee_mult < 1.0) {
        melee_mult = 1.0;
    }
    if (melee_mult > 5.0) {
        melee_mult = 5.0;
    }
    const bool any = no_fall_damage || infinite_sprint || melee_mult > 1.001 ||
                     no_recoil || no_sway || no_fog;
    if (!any && !resolved_) {
        return; /* nothing requested and nothing to restore */
    }
    if (!resolved_) {
        ensure_resolved();
    }
    if (!resolved_) {
        return;
    }

    write_int_if_needed(kSprintUnlimited,
                        infinite_sprint ? 1 : base_i_[kSprintUnlimited]);
    write_float_if_needed(kMeleeRange, (float)(base_f_[kMeleeRange] * melee_mult));
    write_float_if_needed(kBayonetRange, (float)(base_f_[kBayonetRange] * melee_mult));
    write_float_if_needed(kFallMin, no_fall_damage ? 100000.0f : base_f_[kFallMin]);
    write_float_if_needed(kFallMax, no_fall_damage ? 100000.0f : base_f_[kFallMax]);
    write_float_if_needed(kViewKick, no_recoil ? 0.0f : base_f_[kViewKick]);
    write_int_if_needed(kWeaponSway, no_sway ? 1 : base_i_[kWeaponSway]);
    write_int_if_needed(kRFog, no_fog ? 0 : base_i_[kRFog]);
}
