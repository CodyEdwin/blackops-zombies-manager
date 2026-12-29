/*
 * dvar_tunables.cpp - Runtime-resolved engine dvar tunables.
 *
 * Resolution (name scan + validated writable-memory scan) runs on a worker
 * thread so the render thread is never blocked while the game starts up or
 * loads a map. See dvar_tunables.hpp for the dvar_t layout and rationale.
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

/* Dvar name strings live in the module's .rdata section; only pointers into
 * this window are considered when scanning for dvar name-pointer fields. */
constexpr uint32_t kRdataLo = 0x00900000u;
constexpr uint32_t kRdataHi = 0x00C00000u;

constexpr int kMaxAttempts = 150;    /* ~5 min at the 2 s retry interval */
constexpr DWORD kRetrySleepMs = 2000;

bool module_range(uint32_t v)
{
    /* Main module image (Collection Edition base 0x400000, .rdata ends before
     * 0xBDF000). Default value strings and dvar name strings live here. */
    return v >= 0x400000u && v < 0xBDF000u;
}

/* Validate the initial live value of a candidate dvar_t against the range the
 * mod expects for that setting. Keyed by name so the slot table order can grow
 * without keeping a parallel switch in sync. */
bool value_ok(const char *name, int type, int32_t iv, float fv)
{
    if (std::strcmp(name, "g_speed") == 0) {
        return type == 5 && iv >= 1 && iv <= 10000;
    }
    if (std::strcmp(name, "player_sprintUnlimited") == 0 ||
        std::strcmp(name, "anim_disableWeaponSway") == 0 ||
        std::strcmp(name, "r_fog") == 0) {
        return type == 0 && iv >= 0 && iv <= 1;
    }
    if (std::strcmp(name, "cg_thirdPerson") == 0) {
        return type == 5 && iv >= 0 && iv <= 10;
    }
    if (type != 1 || !std::isfinite(fv)) {
        return false;
    }
    if (std::strcmp(name, "player_meleeRange") == 0 ||
        std::strcmp(name, "player_bayonetRange") == 0 ||
        std::strcmp(name, "player_meleeWidth") == 0 ||
        std::strcmp(name, "player_sprintSpeedScale") == 0 ||
        std::strcmp(name, "player_backSpeedScale") == 0 ||
        std::strcmp(name, "player_strafeSpeedScale") == 0) {
        return fv >= 0.05f && fv < 10000.0f;
    }
    if (std::strcmp(name, "bg_fallDamageMinHeight") == 0 ||
        std::strcmp(name, "bg_fallDamageMaxHeight") == 0) {
        return fv >= 1.0f && fv < 10000000.0f;
    }
    if (std::strcmp(name, "bg_viewKickScale") == 0) {
        return fv >= 0.0f && fv < 100.0f;
    }
    if (std::strcmp(name, "cg_fov") == 0) {
        return fv >= 30.0f && fv <= 179.0f;
    }
    if (std::strcmp(name, "cg_thirdPersonRange") == 0) {
        return fv >= 30.0f && fv <= 1000.0f;
    }
    return false;
}

double clampd(double v, double lo, double hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

/* One pass over committed writable memory looking for pointers to any of the
 * still-missing dvar name strings. A candidate struct is accepted only when
 * every field validates; the first valid match fills the slot. */
void scan_memory(const TuneDef *defs, int count, const uintptr_t *name_vas,
                 uintptr_t *addrs, float *base_f, int *base_i)
{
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
                if (v < kRdataLo || v >= kRdataHi) {
                    continue;
                }
                for (int s = 0; s < count; ++s) {
                    if (addrs[s] != 0 || name_vas[s] == 0 || (uintptr_t)v != name_vas[s]) {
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
                    /* +0x14 is a flag byte (seen changing 0 -> 1 on some dvars
                     * after the engine touches them, e.g. cg_fov), so only
                     * require the upper three bytes to stay zero. */
                    if ((int)type != defs[s].type || (pad & 0xFFFFFF00u) != 0 ||
                        hash == 0 || !module_range(defstr)) {
                        continue;
                    }
                    if (defs[s].type == 1) {
                        float fv = 0.0f;
                        if (!mem::read(cand + 0x18, fv) ||
                            !value_ok(defs[s].name, 1, 0, fv)) {
                            continue;
                        }
                        addrs[s] = cand;
                        base_f[s] = fv;
                    } else {
                        int32_t iv = 0;
                        if (!mem::read(cand + 0x18, iv) ||
                            !value_ok(defs[s].name, defs[s].type, iv, 0.0f)) {
                            continue;
                        }
                        addrs[s] = cand;
                        base_i[s] = (int)iv;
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
}

} /* namespace */

void DvarTunables::ensure_resolving()
{
    bool expected = false;
    if (!started_.compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
        return;
    }
    HANDLE thread = CreateThread(nullptr, 0, &DvarTunables::thread_entry, this, 0, nullptr);
    if (thread != nullptr) {
        CloseHandle(thread); /* detached: the thread exits after resolving/giving up */
    } else {
        started_.store(false, std::memory_order_release);
        ZM_LOG_WARN("Tunables: CreateThread failed (%lu); dvar tunables unavailable",
                    (unsigned long)GetLastError());
    }
}

unsigned long __stdcall DvarTunables::thread_entry(void *self)
{
    static_cast<DvarTunables *>(self)->resolve_loop();
    return 0;
}

void DvarTunables::resolve_loop()
{
    static const TuneDef defs[kSlotCount] = {
        { "g_speed", 5, kSpeed },
        { "player_sprintUnlimited", 0, kSprintUnlimited },
        { "player_meleeRange", 1, kMeleeRange },
        { "player_bayonetRange", 1, kBayonetRange },
        { "player_meleeWidth", 1, kMeleeWidth },
        { "bg_fallDamageMinHeight", 1, kFallMin },
        { "bg_fallDamageMaxHeight", 1, kFallMax },
        { "bg_viewKickScale", 1, kViewKick },
        { "anim_disableWeaponSway", 0, kWeaponSway },
        { "player_sprintSpeedScale", 1, kSprintSpeed },
        { "player_backSpeedScale", 1, kBackSpeed },
        { "player_strafeSpeedScale", 1, kStrafeSpeed },
        { "cg_fov", 1, kCgFov },
        { "cg_thirdPerson", 5, kThirdPerson },
        { "cg_thirdPersonRange", 1, kThirdPersonRange },
        { "r_fog", 0, kRFog },
    };

    uintptr_t name_vas[kSlotCount] = {};
    uintptr_t addrs[kSlotCount] = {};
    float base_f[kSlotCount] = {};
    int base_i[kSlotCount] = {};
    int last_pending_log = -1000;

    for (int attempt = 0; attempt < kMaxAttempts; ++attempt) {
        /* 1. Locate each missing dvar name string inside the main module. */
        for (int s = 0; s < kSlotCount; ++s) {
            if (name_vas[s] != 0 || addrs[s] != 0) {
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

        /* 2. Scan writable memory once for pointers to any missing name. */
        bool need_scan = false;
        for (int s = 0; s < kSlotCount; ++s) {
            if (addrs[s] == 0 && name_vas[s] != 0) {
                need_scan = true;
            }
        }
        if (need_scan) {
            scan_memory(defs, kSlotCount, name_vas, addrs, base_f, base_i);
        }

        /* 3. Publish the result only when every slot validated. */
        int missing = 0;
        char pending[512];
        size_t po = 0;
        pending[0] = '\0';
        for (int s = 0; s < kSlotCount; ++s) {
            if (addrs[s] != 0) {
                continue;
            }
            missing++;
            if (po + 48 < sizeof(pending)) {
                po += (size_t)std::snprintf(pending + po, sizeof(pending) - po,
                                            "%s%s", missing > 1 ? ", " : "", defs[s].name);
            }
        }
        if (missing == 0) {
            for (int s = 0; s < kSlotCount; ++s) {
                addrs_[s] = addrs[s];
                base_f_[s] = base_f[s];
                base_i_[s] = base_i[s];
            }
            resolved_.store(true, std::memory_order_release);
            ZM_LOG_INFO("Tunables: dvars resolved (speed=%d melee=%.1f/%.1f bayonet=%.1f "
                        "fall=%.0f/%.0f kick=%.2f sprint=%.2f back=%.2f strafe=%.2f "
                        "fov=%.0f tp=%d/%.0f fog=%d)",
                        base_i[kSpeed], base_f[kMeleeRange], base_f[kMeleeWidth],
                        base_f[kBayonetRange], base_f[kFallMin], base_f[kFallMax],
                        base_f[kViewKick], base_f[kSprintSpeed], base_f[kBackSpeed],
                        base_f[kStrafeSpeed], base_f[kCgFov], base_i[kThirdPerson],
                        base_f[kThirdPersonRange], base_i[kRFog]);
            return;
        }
        /* Log the pending list on the first attempt and roughly every 30 s. */
        if (attempt - last_pending_log >= 15) {
            last_pending_log = attempt;
            ZM_LOG_INFO("Tunables: waiting for %d dvar(s): %s", missing, pending);
        }
        Sleep(kRetrySleepMs);
    }
    ZM_LOG_WARN("Tunables: dvars still missing after %d attempts; tunables stay inactive",
                kMaxAttempts);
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
    if (!resolved_.load(std::memory_order_acquire)) {
        if (mult > 1.001) {
            ensure_resolving();
        }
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

void DvarTunables::apply(const DvarTunableState &state)
{
    const double melee = clampd(state.melee_mult, 1.0, 5.0);
    const double width = clampd(state.melee_width_mult, 1.0, 5.0);
    const double fov = clampd(state.fov, 55.0, 120.0);
    const double tp_range = clampd(state.third_person_range, 60.0, 300.0);
    const bool any = state.no_fall_damage || state.infinite_sprint ||
                     melee > 1.001 || width > 1.001 || state.no_recoil ||
                     state.no_sway || state.no_fog || state.third_person ||
                     std::fabs(fov - 65.0) > 0.01 ||
                     std::fabs(state.sprint_speed_scale - 1.5) > 0.001 ||
                     std::fabs(state.back_speed_scale - 0.7) > 0.001 ||
                     std::fabs(state.strafe_speed_scale - 0.8) > 0.001;
    if (!resolved_.load(std::memory_order_acquire)) {
        if (any) {
            ensure_resolving(); /* worker thread; never blocks the render thread */
        }
        return;
    }

    write_int_if_needed(kSprintUnlimited,
                        state.infinite_sprint ? 1 : base_i_[kSprintUnlimited]);
    write_float_if_needed(kMeleeRange, (float)(base_f_[kMeleeRange] * melee));
    write_float_if_needed(kBayonetRange, (float)(base_f_[kBayonetRange] * melee));
    write_float_if_needed(kMeleeWidth, (float)(base_f_[kMeleeWidth] * width));
    write_float_if_needed(kFallMin, state.no_fall_damage ? 100000.0f : base_f_[kFallMin]);
    write_float_if_needed(kFallMax, state.no_fall_damage ? 100000.0f : base_f_[kFallMax]);
    write_float_if_needed(kViewKick, state.no_recoil ? 0.0f : base_f_[kViewKick]);
    write_int_if_needed(kWeaponSway, state.no_sway ? 1 : base_i_[kWeaponSway]);
    /* Movement speed scales: absolute dvar values clamped to the slider ranges. */
    write_float_if_needed(kSprintSpeed,
                          (float)clampd(state.sprint_speed_scale, 1.0, 3.0));
    write_float_if_needed(kBackSpeed,
                          (float)clampd(state.back_speed_scale, 0.5, 1.5));
    write_float_if_needed(kStrafeSpeed,
                          (float)clampd(state.strafe_speed_scale, 0.5, 1.5));
    /* Camera: cg_fov is written whenever it differs from the live value and
     * returns to the 65-degree default when the slider is back at 65. Third
     * person range is restored whenever third person is switched off. */
    write_float_if_needed(kCgFov, (float)fov);
    write_int_if_needed(kThirdPerson, state.third_person ? 1 : base_i_[kThirdPerson]);
    write_float_if_needed(kThirdPersonRange,
                          state.third_person ? (float)tp_range : base_f_[kThirdPersonRange]);
    write_int_if_needed(kRFog, state.no_fog ? 0 : base_i_[kRFog]);
}
