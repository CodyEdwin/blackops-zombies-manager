/*
 * memory_cheats.cpp - Verified memory actions and the ammo override hook.
 */
#include "memory_cheats.hpp"

#include "log.hpp"
#include "memory.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>

AmmoOverride g_zm_ammo = { 0, 0, { 0, 0 } };
DamageMultiplier g_zm_damage = { 0, 100, { 0, 0 } };
volatile uint32_t g_zm_shot_seq = 0;
volatile uint32_t g_zm_bullet_hit_seq = 0;
volatile uint32_t g_zm_kill_seq = 0;

namespace {

/* G_Damage hook plumbing: the hook function (cdecl, same signature as
 * G_Damage) scales damage for player -> zombie hits and then calls the
 * relocated original prologue through g_damage_orig_fn. */
typedef void (__cdecl *GDamageOrigFn)(void *targ, void *inflictor, void *attacker,
                                      float *dir, float *point, int damage, int dflags,
                                      int mod, int hitloc, int ps_time, int accuracy,
                                      int extra1, int extra2);
GDamageOrigFn g_damage_orig_fn = nullptr;
uintptr_t g_zombie_lo = 0;
uintptr_t g_zombie_hi = 0;
void *g_player_ent = nullptr;

/* Entity health field (same offset as kEntityHealth further below; declared
 * here because the G_Damage hook is defined before the constants block). */
constexpr uint32_t kHookEntityHealth = 0x184;

void __cdecl gdamage_hook(void *targ, void *inflictor, void *attacker, float *dir,
                          float *point, int damage, int flags, int mod, int hitloc,
                          int ps_time, int accuracy, int extra1, int extra2)
{
    /* Count real player -> zombie bullet hits for the Shoot Through Walls
     * bridge (it skips the ghost hit when the real bullet got through). */
    {
        const uintptr_t victim = (uintptr_t)targ;
        if (damage > 0 && damage <= 50000000 && g_player_ent != nullptr &&
            attacker == g_player_ent && victim >= g_zombie_lo && victim < g_zombie_hi) {
            g_zm_bullet_hit_seq = g_zm_bullet_hit_seq + 1;
        }
    }
    if (g_zm_damage.active && g_damage_orig_fn != nullptr) {
        const uintptr_t victim = (uintptr_t)targ;
        const bool victim_is_zombie = victim >= g_zombie_lo && victim < g_zombie_hi;
        /* Leave very large damage (e.g. Kill All's 1e8) and non-player damage
         * untouched; only weapon-style player hits on entity zombies scale. */
        if (damage > 0 && damage <= 50000000 && victim_is_zombie &&
            attacker == g_player_ent) {
            uint64_t scaled = ((uint64_t)(uint32_t)damage *
                               (uint64_t)g_zm_damage.percent) / 100u;
            if (scaled < 1) {
                scaled = 1;
            }
            if (scaled > 50000000u) {
                scaled = 50000000u;
            }
            if ((int)scaled != damage) {
                static int logged_hits = 0;
                if (logged_hits < 12) {
                    ZM_LOG_INFO("Damage multiplier: zombie hit %d -> %u (%.2fx)",
                                damage, (unsigned)scaled,
                                (double)g_zm_damage.percent / 100.0);
                    logged_hits++;
                }
                damage = (int)scaled;
            }
        }
    }
    const uintptr_t victim = (uintptr_t)targ;
    const bool victim_is_zombie = victim >= g_zombie_lo && victim < g_zombie_hi;
    int pre_hp = 0;
    const bool watch_kill =
        victim_is_zombie && g_player_ent != nullptr && attacker == g_player_ent && damage > 0 &&
        damage <= 50000000 && mem::read(victim + kHookEntityHealth, pre_hp) && pre_hp > 0;
    if (g_damage_orig_fn != nullptr) {
        g_damage_orig_fn(targ, inflictor, attacker, dir, point, damage, flags, mod,
                         hitloc, ps_time, accuracy, extra1, extra2);
    }
    /* Kill event for game modes: a player hit dropped a living zombie to 0 HP. */
    if (watch_kill) {
        int post_hp = pre_hp;
        if (mem::read(victim + kHookEntityHealth, post_hp) && post_hp <= 0) {
            g_zm_kill_seq = g_zm_kill_seq + 1;
        }
    }
}

const char *const kMoneyPattern = "A3 ? ? ? ? E8 ? ? ? ? 6A 00 A3";
const char *const kPlayerStatePattern =
    "53 68 ? ? ? ? 89 15 ? ? ? ? E8 ? ? ? ?";
const char *const kAmmoHookPattern = "23 D1 89 50 04 C3 8B";
/* Engine bullet trace entry points (both called only from the weapon fire
 * routine, once per bullet/pellet):
 *   0x7D3CD0  penetrating bullet trace  (sub esp,0x114; xorps xmm0,xmm0; ...)
 *   0x7D42F0  non-penetrating variant   (sub esp,0x58;  xorps xmm0,xmm0; ...)
 * The shoot hook replaces the first 9 bytes with a jump to a trampoline that
 * increments g_zm_shot_seq and replays the overwritten instructions. */
const char *const kBulletPenPattern =
    "81 EC 14 01 00 00 0F 57 C0 53 55 8B AC 24 24 01 00 00";
const char *const kBulletNoPenPattern =
    "83 EC 58 0F 57 C0 8B 47 08 53 55 8B 6C 24 64";
const char *const kEntityListPattern = "BE ? ? ? ? 7E 3A";
const char *const kEntityCountPattern = "03 F1 A3 ? ? ? ?";
/* G_Damage entry: sub esp,0x10; push edi; mov edi,[esp+0x18];
 * cmp byte [edi+0x157],0 (entity take-damage gate). Unique in the exe. */
const char *const kGDamagePattern =
    "83 EC 10 57 8B 7C 24 18 80 BF 57 01 00 00 00 0F 84";
constexpr uint32_t kPointsOffset = 0xA0;
constexpr uint32_t kPlayerOriginOffset = 0x24;
constexpr uint32_t kEntitySize = 0x34C;
constexpr uint32_t kEntityPos1 = 0x18;
constexpr uint32_t kEntityType = 0xBE;
constexpr uint32_t kEntityClientPtr = 0x13C;
constexpr uint32_t kEntityHealth = 0x184;
constexpr uint32_t kEntityMaxHealth = 0x188;
constexpr int16_t kEntityTypeActor = 16;
constexpr uint32_t kMaxEntities = 4096;

/* Client-state fields (client pointer = player entity + 0x13C). The engine
 * `setperk` script method ORs 3 << (2 * perkIndex) into both perk words, and
 * SetMaxHealth / SetClientFlag write the other two fields. */
constexpr uint32_t kClientFlags = 0xE4;
constexpr uint32_t kClientPerkWordA = 0x4FC;
constexpr uint32_t kClientMaxHealth = 0x1AC0;
constexpr uint32_t kClientPerkWordB = 0x1B64;
constexpr uint32_t kDeadshotClientFlag = 12; /* _ZOMBIE_PLAYER_FLAG_DEADSHOT_PERK */
constexpr int kJuggernogHealth = 160;
constexpr int kDefaultPlayerHealth = 100;

/* Note: `level.round_number` lives in the map-dependent GSC VM heap, so it
 * cannot be addressed by a build-wide constant. Round advancement is
 * performed legitimately by ending the current round (Kill All via G_Damage
 * lets the engine's round script run its normal end-of-round transition). */

/* Perk bit indices from the runtime specialty table at 0xbdf2cc (resolved by
 * the engine's string hash and verified against `setperk`). Order matches
 * Cheats::kPerks / the Perks menu. */
struct PerkDef {
    const char *specialty;
    int bit_index;
};
const PerkDef kPerks[] = {
    { "specialty_armorvest", 7 },               /* Juggernog */
    { "specialty_fastreload", 3 },              /* Speed Cola */
    { "specialty_quickrevive", 8 },             /* Quick Revive */
    { "specialty_rof", 10 },                    /* Double Tap Root Beer */
    { "specialty_longersprint", 0 },            /* Stamin-Up */
    { "specialty_flakjacket", 6 },              /* PhD Flopper */
    { "specialty_additionalprimaryweapon", 14 },/* Mule Kick */
    { "specialty_deadshot", 13 },               /* Deadshot Daiquiri */
};
constexpr int kPerkCount = (int)(sizeof(kPerks) / sizeof(kPerks[0]));
constexpr int kPerkJuggernog = 0;
constexpr int kPerkDeadshot = 7;

bool read_imm32(uintptr_t match, size_t disp, uintptr_t &out)
{
    uint32_t value = 0;
    if (!mem::read(match + disp, value)) {
        return false;
    }
    out = (uintptr_t)value;
    return out != 0;
}

/* Allocate RWX memory within +/-1 GB of the hook site for a rel32 jump. */
void *alloc_near(uintptr_t near_addr, size_t size)
{
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uintptr_t step = si.dwAllocationGranularity != 0 ? si.dwAllocationGranularity : 0x10000;
    const uintptr_t lo = near_addr > 0x20000000u ? near_addr - 0x10000000u : 0x00100000u;
    const uintptr_t hi = near_addr + 0x10000000u;
    for (uintptr_t hint = (lo + step - 1) & ~(step - 1); hint < hi; hint += step * 4) {
        MEMORY_BASIC_INFORMATION mbi;
        if (VirtualQuery((LPCVOID)hint, &mbi, sizeof(mbi)) == 0) {
            continue;
        }
        if (mbi.State != MEM_FREE || mbi.RegionSize < size) {
            continue;
        }
        void *mem = VirtualAlloc((LPVOID)hint, size, MEM_COMMIT | MEM_RESERVE,
                                 PAGE_EXECUTE_READWRITE);
        if (mem != nullptr) {
            return mem;
        }
    }
    return VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
}

} /* namespace */

bool MemoryCheats::install_ammo_hook()
{
    const uintptr_t site = mem::pattern_scan(kAmmoHookPattern);
    if (site == 0) {
        ZM_LOG_WARN("Ammo hook: decrement pattern not found; unlimited ammo unavailable");
        return false;
    }
    ammo_site_ = site;
    uint8_t *tramp = reinterpret_cast<uint8_t *>(alloc_near(site, 64));
    if (tramp == nullptr) {
        ZM_LOG_WARN("Ammo hook: could not allocate trampoline");
        return false;
    }
    std::memset(tramp, 0xCC, 64);

    const uint32_t active_addr = (uint32_t)(uintptr_t)&g_zm_ammo.active;
    const uint32_t value_addr = (uint32_t)(uintptr_t)&g_zm_ammo.value;
    size_t o = 0;
    /* cmp dword ptr [g_zm_ammo.active], 0 */
    tramp[o++] = 0x83;
    tramp[o++] = 0x3D;
    std::memcpy(tramp + o, &active_addr, 4);
    o += 4;
    tramp[o++] = 0x00;
    /* je orig (offset 19) */
    tramp[o++] = 0x74;
    tramp[o++] = 0x0A;
    /* active: mov edx, [g_zm_ammo.value]; mov [eax+4], edx; ret */
    tramp[o++] = 0x8B;
    tramp[o++] = 0x15;
    std::memcpy(tramp + o, &value_addr, 4);
    o += 4;
    tramp[o++] = 0x89;
    tramp[o++] = 0x50;
    tramp[o++] = 0x04;
    tramp[o++] = 0xC3;
    /* orig: and edx, ecx; mov [eax+4], edx; ret */
    tramp[o++] = 0x23;
    tramp[o++] = 0xD1;
    tramp[o++] = 0x89;
    tramp[o++] = 0x50;
    tramp[o++] = 0x04;
    tramp[o++] = 0xC3;

    /* Patch the 5-byte clamp block with a relative jump to the trampoline. */
    DWORD old_protect = 0;
    if (!VirtualProtect((LPVOID)site, 5, PAGE_EXECUTE_READWRITE, &old_protect)) {
        ZM_LOG_WARN("Ammo hook: VirtualProtect failed (%lu)", (unsigned long)GetLastError());
        return false;
    }
    uint8_t patch[5];
    patch[0] = 0xE9;
    int32_t rel = (int32_t)((intptr_t)tramp - (intptr_t)(site + 5));
    std::memcpy(patch + 1, &rel, 4);
    std::memcpy((void *)site, patch, sizeof(patch));
    DWORD ignored = 0;
    VirtualProtect((LPVOID)site, 5, old_protect, &ignored);
    FlushInstructionCache(GetCurrentProcess(), (LPCVOID)site, 5);
    ammo_trampoline_ = tramp;
    ammo_hook_ok_ = true;
    ZM_LOG_INFO("Ammo hook installed at 0x%08lx (trampoline=%p)", (unsigned long)site, tramp);
    return true;
}

/* Install a counter hook on one bullet-trace entry point (9 bytes replaced).
 * `pen_variant` selects the original first instructions to replay:
 *   true  -> 81 EC 14 01 00 00 ; 0F 57 C0   (sub esp,0x114; xorps xmm0,xmm0)
 *   false -> 83 EC 58          ; 0F 57 C0   (sub esp,0x58;  xorps xmm0,xmm0)
 * Returns the trampoline pointer in *tramp_out (nullptr on failure). */
static bool patch_bullet_entry(uintptr_t site, bool pen_variant, void **tramp_out)
{
    uint8_t *tramp = reinterpret_cast<uint8_t *>(alloc_near(site, 48));
    if (tramp == nullptr) {
        return false;
    }
    std::memset(tramp, 0xCC, 48);
    size_t o = 0;
    /* inc dword ptr [g_zm_shot_seq] */
    tramp[o++] = 0xFF;
    tramp[o++] = 0x05;
    const uint32_t seq_addr = (uint32_t)(uintptr_t)&g_zm_shot_seq;
    std::memcpy(tramp + o, &seq_addr, 4);
    o += 4;
    /* Replay the overwritten prologue instructions. */
    if (pen_variant) {
        tramp[o++] = 0x81;
        tramp[o++] = 0xEC;
        const uint32_t frame = 0x114;
        std::memcpy(tramp + o, &frame, 4);
        o += 4;
    } else {
        tramp[o++] = 0x83;
        tramp[o++] = 0xEC;
        tramp[o++] = 0x58;
    }
    tramp[o++] = 0x0F;
    tramp[o++] = 0x57;
    tramp[o++] = 0xC0;
    /* jmp site + 9 */
    tramp[o++] = 0xE9;
    const int32_t back = (int32_t)((intptr_t)(site + 9) - (intptr_t)(tramp + o + 4));
    std::memcpy(tramp + o, &back, 4);
    o += 4;

    DWORD old_protect = 0;
    if (!VirtualProtect((LPVOID)site, 9, PAGE_EXECUTE_READWRITE, &old_protect)) {
        return false;
    }
    uint8_t patch[9];
    patch[0] = 0xE9;
    const int32_t rel = (int32_t)((intptr_t)tramp - (intptr_t)(site + 5));
    std::memcpy(patch + 1, &rel, 4);
    patch[5] = 0x90;
    patch[6] = 0x90;
    patch[7] = 0x90;
    patch[8] = 0x90;
    std::memcpy((void *)site, patch, sizeof(patch));
    DWORD ignored = 0;
    VirtualProtect((LPVOID)site, 9, old_protect, &ignored);
    FlushInstructionCache(GetCurrentProcess(), (LPCVOID)site, 9);
    *tramp_out = tramp;
    return true;
}

bool MemoryCheats::install_shot_hook()
{
    const uintptr_t pen_site = mem::pattern_scan(kBulletPenPattern);
    const uintptr_t nopen_site = mem::pattern_scan(kBulletNoPenPattern);
    int installed = 0;
    if (pen_site != 0) {
        void *tramp = nullptr;
        if (patch_bullet_entry(pen_site, true, &tramp)) {
            installed++;
            ZM_LOG_INFO("Shoot hook: bullet trace 0x%08lx hooked (trampoline=%p)",
                        (unsigned long)pen_site, tramp);
        }
    }
    if (nopen_site != 0) {
        void *tramp = nullptr;
        if (patch_bullet_entry(nopen_site, false, &tramp)) {
            installed++;
            ZM_LOG_INFO("Shoot hook: non-penetrating bullet trace 0x%08lx hooked (trampoline=%p)",
                        (unsigned long)nopen_site, tramp);
        }
    }
    shot_hooks_installed_ = installed;
    if (installed == 0) {
        ZM_LOG_WARN("Shoot hook: bullet trace patterns not found; Shoot Through Walls unavailable");
    }
    return installed > 0;
}

bool MemoryCheats::install_damage_hook()
{
    const uintptr_t site = mem::pattern_scan(kGDamagePattern);
    if (site == 0) {
        ZM_LOG_WARN("Damage hook: G_Damage pattern not found; damage multiplier unavailable");
        return false;
    }
    /* The first 8 bytes are position-independent prologue instructions:
     * 83 EC 10       sub esp,0x10
     * 57             push edi
     * 8B 7C 24 18    mov edi,[esp+0x18]   (edi = targ)
     * Copy them to a trampoline that jumps back to site+8. */
    static const uint8_t kPrologue[8] = { 0x83, 0xEC, 0x10, 0x57,
                                          0x8B, 0x7C, 0x24, 0x18 };
    const intptr_t delta = (intptr_t)&gdamage_hook - (intptr_t)(site + 5);
    if (delta < -2000000000LL || delta > 2000000000LL) {
        ZM_LOG_WARN("Damage hook: hook function out of rel32 range; damage multiplier unavailable");
        return false;
    }
    uint8_t *tramp = reinterpret_cast<uint8_t *>(alloc_near(site, 64));
    if (tramp == nullptr) {
        ZM_LOG_WARN("Damage hook: could not allocate trampoline");
        return false;
    }
    std::memcpy(tramp, kPrologue, sizeof(kPrologue));
    tramp[8] = 0xE9;
    const int32_t back_rel = (int32_t)((intptr_t)(site + 8) - (intptr_t)(tramp + 13));
    std::memcpy(tramp + 9, &back_rel, 4);
    tramp[13] = 0xCC;

    DWORD old_protect = 0;
    if (!VirtualProtect((LPVOID)site, 8, PAGE_EXECUTE_READWRITE, &old_protect)) {
        ZM_LOG_WARN("Damage hook: VirtualProtect failed (%lu)", (unsigned long)GetLastError());
        return false;
    }
    uint8_t patch[8];
    patch[0] = 0xE9;
    const int32_t rel = (int32_t)delta;
    std::memcpy(patch + 1, &rel, 4);
    patch[5] = 0x90;
    patch[6] = 0x90;
    patch[7] = 0x90;
    std::memcpy((void *)site, patch, sizeof(patch));
    DWORD ignored = 0;
    VirtualProtect((LPVOID)site, 8, old_protect, &ignored);
    FlushInstructionCache(GetCurrentProcess(), (LPCVOID)site, 8);
    FlushInstructionCache(GetCurrentProcess(), (LPCVOID)tramp, 16);

    g_damage_ = reinterpret_cast<GDamageFn>(site);
    damage_orig_ = reinterpret_cast<GDamageFn>(tramp);
    g_damage_orig_fn = reinterpret_cast<GDamageOrigFn>(tramp);
    damage_hook_ok_ = true;
    ZM_LOG_INFO("MemoryCheats: G_Damage at 0x%08lx (hook installed, trampoline=%p)",
                (unsigned long)site, tramp);
    return true;
}

bool MemoryCheats::resolve()
{
    points_ready_ = false;
    position_ready_ = false;
    ammo_ready_ = false;
    money_ptr_var_ = 0;
    player_state_base_ = 0;
    player_origin_addr_ = 0;
    entity_list_ = 0;
    entity_count_ = 0;
    g_damage_ = nullptr;
    damage_orig_ = nullptr;
    damage_hook_ok_ = false;
    g_damage_orig_fn = nullptr;
    g_zombie_lo = 0;
    g_zombie_hi = 0;
    g_player_ent = nullptr;
    g_zm_damage.active = 0;
    for (int i = 0; i < kHealthSlots; ++i) {
        health_slots_[i].used = false;
    }

    /* Points: the first instruction stores the player-data pointer into a
     * static variable; its immediate is the address of that pointer. */
    const uintptr_t money = mem::pattern_scan(kMoneyPattern);
    uintptr_t money_var = 0;
    if (money != 0 && read_imm32(money, 1, money_var)) {
        money_ptr_var_ = money_var;
        points_ready_ = true;
        ZM_LOG_INFO("MemoryCheats: points pointer variable at 0x%08lx", (unsigned long)money_var);
    }

    /* Local player state: `push <base>; mov [var], edx; call ...`; the player
     * origin vector sits at base + 0x24 (verified against entity[0] pos4). */
    const uintptr_t pstate = mem::pattern_scan(kPlayerStatePattern);
    uintptr_t pstate_base = 0;
    if (pstate != 0 && read_imm32(pstate, 2, pstate_base)) {
        player_state_base_ = pstate_base;
        player_origin_addr_ = pstate_base + kPlayerOriginOffset;
        position_ready_ = true;
        ZM_LOG_INFO("MemoryCheats: playerState base at 0x%08lx, origin at 0x%08lx",
                    (unsigned long)player_state_base_,
                    (unsigned long)player_origin_addr_);
    }

    /* Entity list for zombie/perk controls. */
    const uintptr_t elist = mem::pattern_scan(kEntityListPattern);
    const uintptr_t ecount = mem::pattern_scan(kEntityCountPattern);
    uintptr_t list_base = 0;
    uintptr_t count_addr = 0;
    if (elist != 0 && ecount != 0 && read_imm32(elist, 1, list_base) &&
        read_imm32(ecount, 3, count_addr)) {
        entity_list_ = list_base;
        entity_count_ = count_addr;
        ZM_LOG_INFO("MemoryCheats: entities=0x%08lx count=0x%08lx",
                    (unsigned long)entity_list_, (unsigned long)entity_count_);
    }

    if (entity_list_ != 0) {
        g_zombie_lo = entity_list_;
        g_zombie_hi = entity_list_ + (uintptr_t)kMaxEntities * kEntitySize;
        g_player_ent = reinterpret_cast<void *>(entity_list_);
    }

    /* G_Damage is used by Kill All and by the damage multiplier hook. */
    if (!install_damage_hook()) {
        const uintptr_t gdamage = mem::pattern_scan(kGDamagePattern);
        if (gdamage != 0) {
            g_damage_ = reinterpret_cast<GDamageFn>(gdamage);
            ZM_LOG_INFO("MemoryCheats: G_Damage at 0x%08lx (hook not installed; Kill All only)",
                        (unsigned long)gdamage);
        } else {
            ZM_LOG_WARN("MemoryCheats: G_Damage pattern not found; Kill All unavailable");
        }
    }

    if (install_ammo_hook()) {
        ammo_ready_ = true;
    }
    shot_hook_ok_ = install_shot_hook();
    return resolved();
}

/* ------------------------------------------------------------------------- */
/* Points                                                                     */
/* ------------------------------------------------------------------------- */

bool MemoryCheats::read_points(int &out) const
{
    if (!points_ready_) {
        return false;
    }
    uint32_t ptr = 0;
    if (!mem::read(money_ptr_var_, ptr) || ptr < 0x10000 || ptr > 0x7FFFFFFF) {
        return false;
    }
    int32_t value = 0;
    if (!mem::read((uintptr_t)ptr + kPointsOffset, value)) {
        return false;
    }
    out = (int)value;
    return true;
}

bool MemoryCheats::write_points(int value)
{
    if (!points_ready_) {
        return false;
    }
    uint32_t ptr = 0;
    if (!mem::read(money_ptr_var_, ptr) || ptr < 0x10000 || ptr > 0x7FFFFFFF) {
        return false;
    }
    if (value < 0) {
        value = 0;
    }
    if (value > 999999999) {
        value = 999999999;
    }
    int32_t v = (int32_t)value;
    return mem::write((uintptr_t)ptr + kPointsOffset, v);
}

bool MemoryCheats::add_points(int delta)
{
    int current = 0;
    if (!read_points(current)) {
        return false;
    }
    long long next = (long long)current + (long long)delta;
    if (next < 0) {
        next = 0;
    }
    if (next > 999999999) {
        next = 999999999;
    }
    return write_points((int)next);
}

/* ------------------------------------------------------------------------- */
/* Player origin                                                              */
/* ------------------------------------------------------------------------- */

bool MemoryCheats::read_position(float out[3]) const
{
    if (!position_ready_ || out == nullptr) {
        return false;
    }
    float pos[3] = { 0.0f, 0.0f, 0.0f };
    if (!mem::read_bytes(player_origin_addr_, pos, sizeof(pos))) {
        return false;
    }
    if (!std::isfinite(pos[0]) || !std::isfinite(pos[1]) || !std::isfinite(pos[2])) {
        return false;
    }
    std::memcpy(out, pos, sizeof(pos));
    return true;
}

bool MemoryCheats::write_position(const float pos[3])
{
    if (!position_ready_ || pos == nullptr) {
        return false;
    }
    if (!std::isfinite(pos[0]) || !std::isfinite(pos[1]) || !std::isfinite(pos[2])) {
        return false;
    }
    return mem::write_bytes(player_origin_addr_, pos, sizeof(float) * 3);
}

/* ------------------------------------------------------------------------- */
/* Unlimited ammo                                                             */
/* ------------------------------------------------------------------------- */

void MemoryCheats::set_ammo_override(bool active, int clip_value)
{
    if (!ammo_hook_ok_) {
        g_zm_ammo.active = 0;
        return;
    }
    if (clip_value < 1) {
        clip_value = 1;
    }
    if (clip_value > 999) {
        clip_value = 999;
    }
    g_zm_ammo.value = (uint32_t)clip_value;
    g_zm_ammo.active = active ? 1u : 0u;
}

/* ------------------------------------------------------------------------- */
/* Perks                                                                      */
/* ------------------------------------------------------------------------- */

int MemoryCheats::perk_count()
{
    return kPerkCount;
}

uintptr_t MemoryCheats::client_ptr() const
{
    if (entity_list_ == 0) {
        return 0;
    }
    uint32_t client = 0;
    if (!mem::read(entity_list_ + kEntityClientPtr, client)) {
        return 0;
    }
    if (client < 0x10000u || client > 0x7FFFFFFFu) {
        return 0;
    }
    return (uintptr_t)client;
}

bool MemoryCheats::perks_ready() const
{
    const uintptr_t client = client_ptr();
    if (client == 0) {
        return false;
    }
    return mem::is_writable(client + kClientPerkWordA, sizeof(uint32_t)) &&
           mem::is_writable(client + kClientPerkWordB, sizeof(uint32_t));
}

bool MemoryCheats::has_perk(int menu_index) const
{
    if (menu_index < 0 || menu_index >= kPerkCount) {
        return false;
    }
    const uintptr_t client = client_ptr();
    if (client == 0) {
        return false;
    }
    uint32_t word = 0;
    if (!mem::read(client + kClientPerkWordA, word)) {
        return false;
    }
    const uint32_t mask = 3u << (kPerks[menu_index].bit_index * 2);
    return (word & mask) != 0;
}

bool MemoryCheats::write_perk_bits(uint32_t add_mask, uint32_t clear_mask)
{
    const uintptr_t client = client_ptr();
    if (client == 0) {
        return false;
    }
    const uint32_t fields[2] = { kClientPerkWordA, kClientPerkWordB };
    for (int i = 0; i < 2; ++i) {
        uint32_t current = 0;
        if (!mem::read(client + fields[i], current)) {
            return false;
        }
        const uint32_t next = (current | add_mask) & ~clear_mask;
        if (next != current && !mem::write(client + fields[i], next)) {
            return false;
        }
    }
    return true;
}

bool MemoryCheats::set_player_max_health(int value)
{
    if (entity_list_ == 0) {
        return false;
    }
    const int32_t v = (int32_t)value;
    const bool wrote_entity = mem::write(entity_list_ + kEntityHealth, v) &&
                              mem::write(entity_list_ + kEntityMaxHealth, v);
    const uintptr_t client = client_ptr();
    if (client != 0) {
        (void)mem::write(client + kClientMaxHealth, v);
    }
    return wrote_entity;
}

bool MemoryCheats::grant_perk(int menu_index)
{
    if (menu_index < 0 || menu_index >= kPerkCount) {
        return false;
    }
    const uintptr_t client = client_ptr();
    if (client == 0) {
        return false;
    }
    const uint32_t mask = 3u << (kPerks[menu_index].bit_index * 2);
    if (!write_perk_bits(mask, 0)) {
        return false;
    }

    /* Side effects of the script give_perk() that live in engine state:
     *  - Juggernog: SetMaxHealth(160) (health, max health, client copy).
     *  - Deadshot: SetClientFlag(_ZOMBIE_PLAYER_FLAG_DEADSHOT_PERK = 12). */
    if (menu_index == kPerkJuggernog) {
        (void)set_player_max_health(kJuggernogHealth);
    } else if (menu_index == kPerkDeadshot) {
        uint32_t flags = 0;
        if (mem::read(client + kClientFlags, flags)) {
            (void)mem::write(client + kClientFlags, flags | (1u << kDeadshotClientFlag));
        }
    }
    return true;
}

int MemoryCheats::grant_all_perks()
{
    int granted = 0;
    for (int i = 0; i < kPerkCount; ++i) {
        if (grant_perk(i)) {
            granted++;
        }
    }
    return granted;
}

bool MemoryCheats::remove_all_perks()
{
    const uintptr_t client = client_ptr();
    if (client == 0) {
        return false;
    }
    uint32_t mask = 0;
    for (int i = 0; i < kPerkCount; ++i) {
        mask |= 3u << (kPerks[i].bit_index * 2);
    }
    if (!write_perk_bits(0, mask)) {
        return false;
    }
    uint32_t flags = 0;
    if (mem::read(client + kClientFlags, flags)) {
        (void)mem::write(client + kClientFlags, flags & ~(1u << kDeadshotClientFlag));
    }
    (void)set_player_max_health(kDefaultPlayerHealth);
    return true;
}

/* ------------------------------------------------------------------------- */
/* Zombie entity controls                                                     */
/* ------------------------------------------------------------------------- */

bool MemoryCheats::nearest_zombie_position(float out[3]) const
{
    if (!zombie_ready() || out == nullptr) {
        return false;
    }
    float ppos[3] = { 0.0f, 0.0f, 0.0f };
    if (!read_position(ppos)) {
        return false;
    }
    uint32_t count = 0;
    if (!mem::read(entity_count_, count) || count == 0 || count > kMaxEntities) {
        return false;
    }
    if (!mem::is_readable(entity_list_, (size_t)count * kEntitySize)) {
        return false;
    }
    const uint8_t *base = reinterpret_cast<const uint8_t *>(entity_list_);
    float best[3] = { 0.0f, 0.0f, 0.0f };
    float best_d = 1.0e30f;
    for (uint32_t i = 0; i < count; ++i) {
        const uint8_t *ent = base + (size_t)i * kEntitySize;
        int16_t type = 0;
        int32_t health = 0;
        std::memcpy(&type, ent + kEntityType, sizeof(type));
        std::memcpy(&health, ent + kEntityHealth, sizeof(health));
        if (type != kEntityTypeActor || health <= 0) {
            continue;
        }
        float feet[3];
        std::memcpy(feet, ent + kEntityPos1, sizeof(feet));
        if (!std::isfinite(feet[0]) || !std::isfinite(feet[1]) || !std::isfinite(feet[2])) {
            continue;
        }
        const float dx = feet[0] - ppos[0];
        const float dy = feet[1] - ppos[1];
        const float dz = feet[2] - ppos[2];
        const float d = dx * dx + dy * dy + dz * dz;
        if (d < best_d) {
            best_d = d;
            std::memcpy(best, feet, sizeof(best));
        }
    }
    if (best_d >= 1.0e29f) {
        return false;
    }
    /* Offset 32 units toward the player so we do not land inside the model. */
    const float dx = ppos[0] - best[0];
    const float dy = ppos[1] - best[1];
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len > 1.0f) {
        best[0] += dx / len * 32.0f;
        best[1] += dy / len * 32.0f;
    }
    std::memcpy(out, best, sizeof(best));
    return true;
}

void MemoryCheats::set_damage_multiplier(double mult)
{
    if (!damage_hook_ok_) {
        g_zm_damage.active = 0;
        return;
    }
    if (!std::isfinite(mult) || mult < 1.0) {
        mult = 1.0;
    }
    if (mult > 100.0) {
        mult = 100.0;
    }
    uint32_t pct = (uint32_t)(mult * 100.0 + 0.5);
    if (pct < 100u) {
        pct = 100u;
    }
    if (pct > 10000u) {
        pct = 10000u;
    }
    g_zm_damage.percent = pct;
    g_zm_damage.active = (pct != 100u) ? 1u : 0u;
}

int MemoryCheats::apply_zombie_health_multiplier(double mult)
{
    if (!zombie_ready() || !std::isfinite(mult)) {
        return 0;
    }
    if (mult < 1.0) {
        mult = 1.0;
    }
    if (mult > 10.0) {
        mult = 10.0;
    }
    uint32_t count = 0;
    if (!mem::read(entity_count_, count) || count == 0 || count > kMaxEntities) {
        for (int k = 0; k < kHealthSlots; ++k) {
            health_slots_[k].used = false;
        }
        return 0;
    }
    const uintptr_t bytes = (uintptr_t)count * kEntitySize;
    if (!mem::is_readable(entity_list_, (size_t)bytes)) {
        return 0;
    }
    bool seen[kHealthSlots] = {};
    uint8_t *base = reinterpret_cast<uint8_t *>(entity_list_);
    int adjusted = 0;
    for (uint32_t i = 0; i < count; ++i) {
        uint8_t *ent = base + (size_t)i * kEntitySize;
        int16_t type = 0;
        int32_t hp = 0;
        int32_t max_hp = 0;
        std::memcpy(&type, ent + kEntityType, sizeof(type));
        std::memcpy(&hp, ent + kEntityHealth, sizeof(hp));
        std::memcpy(&max_hp, ent + kEntityMaxHealth, sizeof(max_hp));
        if (type != kEntityTypeActor || hp <= 0 || max_hp <= 0) {
            continue;
        }
        int s = -1;
        for (int k = 0; k < kHealthSlots; ++k) {
            if (health_slots_[k].used && health_slots_[k].index == (int)i) {
                s = k;
                break;
            }
        }
        if (s < 0) {
            for (int k = 0; k < kHealthSlots; ++k) {
                if (!health_slots_[k].used) {
                    s = k;
                    break;
                }
            }
            if (s < 0) {
                continue; /* table full; zombies are <= 24 alive in practice */
            }
            ZombieHealthSlot &ns = health_slots_[s];
            ns.index = (int)i;
            ns.base_max = max_hp;
            ns.written_max = max_hp;
            ns.manual = false;
            ns.used = true;
        }
        seen[s] = true;
        ZombieHealthSlot &sl = health_slots_[s];
        if (sl.manual) {
            if (max_hp == sl.written_max) {
                continue; /* Weaken set it to 1 HP; keep it until it dies/changes */
            }
            sl.manual = false;
            sl.base_max = max_hp;
            sl.written_max = max_hp;
        } else if (max_hp != sl.written_max) {
            /* External change or entity index reused by a fresh zombie. */
            sl.base_max = max_hp;
            sl.written_max = max_hp;
        }
        long long scaled = (long long)std::llround((double)sl.base_max * mult);
        if (scaled < 1) {
            scaled = 1;
        }
        if (scaled > 20000000LL) {
            scaled = 20000000LL;
        }
        const int target = (int)scaled;
        if (target == max_hp) {
            continue;
        }
        long long nh = (long long)hp * (long long)target / (long long)max_hp;
        if (nh < 1) {
            nh = 1;
        }
        if (nh > target) {
            nh = target;
        }
        const int32_t new_hp = (int32_t)nh;
        const uintptr_t ent_addr = entity_list_ + (uintptr_t)i * kEntitySize;
        if (mem::write(ent_addr + kEntityMaxHealth, target) &&
            mem::write(ent_addr + kEntityHealth, new_hp)) {
            sl.written_max = target;
            adjusted++;
        }
    }
    for (int k = 0; k < kHealthSlots; ++k) {
        if (health_slots_[k].used && !seen[k]) {
            health_slots_[k].used = false;
        }
    }
    return adjusted;
}

int MemoryCheats::alive_zombie_count() const
{
    if (!zombie_ready()) {
        return 0;
    }
    uint32_t count = 0;
    if (!mem::read(entity_count_, count) || count == 0 || count > kMaxEntities) {
        return 0;
    }
    const uint8_t *base = reinterpret_cast<const uint8_t *>(entity_list_);
    int alive = 0;
    for (uint32_t i = 0; i < count; ++i) {
        const uint8_t *ent = base + (size_t)i * kEntitySize;
        int16_t type = 0;
        int32_t health = 0;
        std::memcpy(&type, ent + kEntityType, sizeof(type));
        std::memcpy(&health, ent + kEntityHealth, sizeof(health));
        if (type == kEntityTypeActor && health > 0) {
            alive++;
        }
    }
    return alive;
}

int MemoryCheats::alive_zombie_max_health() const
{
    if (!zombie_ready()) {
        return 0;
    }
    uint32_t count = 0;
    if (!mem::read(entity_count_, count) || count == 0 || count > kMaxEntities) {
        return 0;
    }
    const uint8_t *base = reinterpret_cast<const uint8_t *>(entity_list_);
    int highest = 0;
    for (uint32_t i = 0; i < count; ++i) {
        const uint8_t *ent = base + (size_t)i * kEntitySize;
        int16_t type = 0;
        int32_t health = 0;
        int32_t max_health = 0;
        std::memcpy(&type, ent + kEntityType, sizeof(type));
        std::memcpy(&health, ent + kEntityHealth, sizeof(health));
        std::memcpy(&max_health, ent + kEntityMaxHealth, sizeof(max_health));
        if (type == kEntityTypeActor && health > 0 && max_health > highest) {
            highest = max_health;
        }
    }
    return highest;
}

int MemoryCheats::kill_all_zombies()
{
    if (!kill_ready()) {
        return 0;
    }
    uint32_t count = 0;
    if (!mem::read(entity_count_, count) || count == 0 || count > kMaxEntities) {
        return 0;
    }
    const uintptr_t bytes = (uintptr_t)count * kEntitySize;
    if (!mem::is_readable(entity_list_, (size_t)bytes)) {
        return 0;
    }
    /* Direction and impact point come from the player to the zombie's chest
     * (the engine uses them for hit reactions and the script damage event). */
    float player_pos[3] = { 0.0f, 0.0f, 0.0f };
    if (!read_position(player_pos)) {
        (void)mem::read_bytes(entity_list_ + kEntityPos1, player_pos, sizeof(player_pos));
    }
    uint8_t *base = reinterpret_cast<uint8_t *>(entity_list_);
    void *player_entity = reinterpret_cast<void *>(entity_list_);
    int killed = 0;
    for (uint32_t i = 0; i < count; ++i) {
        uint8_t *ent = base + (size_t)i * kEntitySize;
        int16_t type = 0;
        int32_t health = 0;
        std::memcpy(&type, ent + kEntityType, sizeof(type));
        std::memcpy(&health, ent + kEntityHealth, sizeof(health));
        if (type != kEntityTypeActor || health <= 0) {
            continue;
        }
        float feet[3] = { 0.0f, 0.0f, 0.0f };
        std::memcpy(feet, ent + kEntityPos1, sizeof(feet));
        float point[3] = { feet[0], feet[1], feet[2] + 48.0f };
        float dir[3] = { point[0] - player_pos[0], point[1] - player_pos[1],
                         point[2] - player_pos[2] };
        float len = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
        if (len > 1e-3f && std::isfinite(len)) {
            dir[0] /= len;
            dir[1] /= len;
            dir[2] /= len;
        } else {
            dir[0] = 0.0f;
            dir[1] = 0.0f;
            dir[2] = 1.0f;
        }
        /* G_Damage(targ, inflictor, attacker, dir, point, damage, flags,
         * mod, hitloc?, hitlocTableIdx, 0, 0, 0). mod must be a real means
         * of death (0 = MOD_UNKNOWN): passing -1 makes G_Damage drop the
         * hit before applying damage. The hit-location table index 0
         * (none) scales damage by 1.0. Verified live: health 150 -> -999,
         * kill counted and points awarded. */
        GDamageFn damage_fn = damage_orig_ != nullptr ? damage_orig_ : g_damage_;
        damage_fn(ent, player_entity, player_entity, dir, point, 100000000,
                  0, 0, -1, 0, 0, 0, 0);
        killed++;
    }
    return killed;
}

bool MemoryCheats::shoot_through_hit(int entity_index, int damage)
{
    if (!zombie_ready() || entity_index < 0 || (uint32_t)entity_index >= kMaxEntities || damage <= 0) {
        return false;
    }
    uint8_t *ent = reinterpret_cast<uint8_t *>(entity_list_) + (size_t)entity_index * kEntitySize;
    int16_t type = 0;
    int32_t health = 0;
    std::memcpy(&type, ent + kEntityType, sizeof(type));
    std::memcpy(&health, ent + kEntityHealth, sizeof(health));
    if (type != kEntityTypeActor || health <= 0) {
        return false;
    }
    GDamageFn damage_fn = g_damage_orig_fn != nullptr ? g_damage_orig_fn : g_damage_;
    if (damage_fn == nullptr) {
        return false;
    }
    float feet[3] = { 0.0f, 0.0f, 0.0f };
    std::memcpy(feet, ent + kEntityPos1, sizeof(feet));
    float point[3] = { feet[0], feet[1], feet[2] + 48.0f };
    float dir[3] = { 0.0f, 0.0f, 1.0f };
    float ppos[3] = { 0.0f, 0.0f, 0.0f };
    if (read_position(ppos)) {
        dir[0] = point[0] - ppos[0];
        dir[1] = point[1] - ppos[1];
        dir[2] = point[2] - ppos[2];
        const float len = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
        if (len > 1e-3f && std::isfinite(len)) {
            dir[0] /= len;
            dir[1] /= len;
            dir[2] /= len;
        } else {
            dir[0] = 0.0f;
            dir[1] = 0.0f;
            dir[2] = 1.0f;
        }
    }
    void *player_entity = reinterpret_cast<void *>(entity_list_);
    /* Same calling convention as Kill All: mod = 0 (MOD_UNKNOWN is dropped by
     * G_Damage), hitloc table index -1 (none) applies full damage. The
     * original function (bypassing our hook) is used so the ghost hit does
     * not count as a "real" hit or get scaled twice. */
    damage_fn(ent, player_entity, player_entity, dir, point, damage, 0, 0, -1, 0, 0, 0, 0);
    return true;
}

bool MemoryCheats::player_health(int &hp, int &max_hp) const
{
    if (entity_list_ == 0) {
        return false;
    }
    hp = 0;
    max_hp = 0;
    if (!mem::read(entity_list_ + kEntityHealth, hp) || !mem::read(entity_list_ + kEntityMaxHealth, max_hp)) {
        return false;
    }
    return true;
}

bool MemoryCheats::heal_player(int amount)
{
    if (entity_list_ == 0 || amount <= 0) {
        return false;
    }
    int hp = 0;
    int max_hp = 0;
    if (!player_health(hp, max_hp) || hp <= 0 || max_hp <= 0) {
        return false;
    }
    const int target = hp + amount > max_hp ? max_hp : hp + amount;
    if (target == hp) {
        return true;
    }
    return mem::write(entity_list_ + kEntityHealth, (int32_t)target);
}

bool MemoryCheats::damage_player(int damage)
{
    if (entity_list_ == 0 || damage <= 0) {
        return false;
    }
    GDamageFn damage_fn = g_damage_orig_fn != nullptr ? g_damage_orig_fn : g_damage_;
    if (damage_fn == nullptr) {
        return false;
    }
    float feet[3] = { 0.0f, 0.0f, 0.0f };
    std::memcpy(feet, reinterpret_cast<const void *>(entity_list_ + kEntityPos1), sizeof(feet));
    float point[3] = { feet[0], feet[1], feet[2] + 48.0f };
    float dir[3] = { 0.0f, 0.0f, -1.0f };
    /* World/self damage (attackers null) so it is not credited to the player
     * and does not trip the kill/damage counters. */
    damage_fn(reinterpret_cast<void *>(entity_list_), nullptr, nullptr, dir, point, damage, 0, 0,
              -1, 0, 0, 0, 0);
    return true;
}

int MemoryCheats::weaken_zombies()
{
    if (!zombie_ready()) {
        return 0;
    }
    uint32_t count = 0;
    if (!mem::read(entity_count_, count) || count == 0 || count > kMaxEntities) {
        return 0;
    }
    const uintptr_t bytes = (uintptr_t)count * kEntitySize;
    if (!mem::is_readable(entity_list_, (size_t)bytes) ||
        !mem::is_writable(entity_list_, (size_t)bytes)) {
        return 0;
    }
    const uint8_t *base = reinterpret_cast<const uint8_t *>(entity_list_);
    int weak = 0;
    for (uint32_t i = 0; i < count; ++i) {
        const uint8_t *ent = base + (size_t)i * kEntitySize;
        int16_t type = 0;
        int32_t health = 0;
        std::memcpy(&type, ent + kEntityType, sizeof(type));
        std::memcpy(&health, ent + kEntityHealth, sizeof(health));
        if (type != kEntityTypeActor || health <= 0) {
            continue;
        }
        const uintptr_t ent_addr = entity_list_ + (uintptr_t)i * kEntitySize;
        int32_t one = 1;
        if (mem::write(ent_addr + kEntityHealth, one) &&
            mem::write(ent_addr + kEntityMaxHealth, one)) {
            weak++;
            /* Mark the health slot as manually weakened so the health
             * multiplier does not rescale this 1 HP zombie. */
            int s = -1;
            for (int k = 0; k < kHealthSlots; ++k) {
                if (health_slots_[k].used && health_slots_[k].index == (int)i) {
                    s = k;
                    break;
                }
            }
            if (s < 0) {
                for (int k = 0; k < kHealthSlots; ++k) {
                    if (!health_slots_[k].used) {
                        s = k;
                        break;
                    }
                }
                if (s >= 0) {
                    health_slots_[s].index = (int)i;
                    health_slots_[s].used = true;
                }
            }
            if (s >= 0) {
                health_slots_[s].manual = true;
                health_slots_[s].base_max = 1;
                health_slots_[s].written_max = 1;
            }
        }
    }
    return weak;
}

void MemoryCheats::set_zombie_freeze(bool freeze)
{
    freeze_active_ = false;
    frozen_count_ = 0;
    if (!freeze || !zombie_ready()) {
        return;
    }
    uint32_t count = 0;
    if (!mem::read(entity_count_, count) || count == 0 || count > kMaxEntities) {
        return;
    }
    const uintptr_t bytes = (uintptr_t)count * kEntitySize;
    if (!mem::is_readable(entity_list_, (size_t)bytes)) {
        return;
    }
    const uint8_t *base = reinterpret_cast<const uint8_t *>(entity_list_);
    for (uint32_t i = 0; i < count && frozen_count_ < 64; ++i) {
        const uint8_t *ent = base + (size_t)i * kEntitySize;
        int16_t type = 0;
        int32_t health = 0;
        std::memcpy(&type, ent + kEntityType, sizeof(type));
        std::memcpy(&health, ent + kEntityHealth, sizeof(health));
        if (type != kEntityTypeActor || health <= 0) {
            continue;
        }
        FrozenZombie &f = frozen_[frozen_count_++];
        f.index = (int)i;
        std::memcpy(f.feet, ent + kEntityPos1, sizeof(f.feet));
        if (!std::isfinite(f.feet[0]) || !std::isfinite(f.feet[1]) || !std::isfinite(f.feet[2])) {
            frozen_count_--;
        }
    }
    freeze_active_ = frozen_count_ > 0;
    ZM_LOG_INFO("Freeze zombies: pinned %d zombies", frozen_count_);
}

int MemoryCheats::apply_zombie_freeze()
{
    if (!freeze_active_ || frozen_count_ == 0 || !zombie_ready()) {
        return 0;
    }
    uint32_t count = 0;
    if (!mem::read(entity_count_, count) || count == 0 || count > kMaxEntities) {
        return 0;
    }
    int applied = 0;
    for (int k = 0; k < frozen_count_; ++k) {
        const FrozenZombie &f = frozen_[k];
        if (f.index < 0 || (uint32_t)f.index >= count) {
            continue;
        }
        const uintptr_t ent = entity_list_ + (uintptr_t)f.index * kEntitySize;
        /* Keep both the integer foot origin (+0x18) and the interpolated
         * origin copy (+0x11C) pinned so movement/AI cannot advance. */
        if (mem::write_bytes(ent + kEntityPos1, f.feet, sizeof(f.feet)) &&
            mem::write_bytes(ent + 0x11C, f.feet, sizeof(f.feet))) {
            applied++;
        }
    }
    return applied;
}

int MemoryCheats::teleport_zombies_to_player()
{
    if (!zombie_ready() || !position_ready()) {
        return 0;
    }
    float ppos[3] = { 0.0f, 0.0f, 0.0f };
    if (!read_position(ppos)) {
        return 0;
    }
    uint32_t count = 0;
    if (!mem::read(entity_count_, count) || count == 0 || count > kMaxEntities) {
        return 0;
    }
    if (!mem::is_readable(entity_list_, (size_t)count * kEntitySize)) {
        return 0;
    }

    const uint8_t *base = reinterpret_cast<const uint8_t *>(entity_list_);
    int alive = 0;
    for (uint32_t i = 0; i < count; ++i) {
        const uint8_t *ent = base + (size_t)i * kEntitySize;
        int16_t type = 0;
        int32_t health = 0;
        std::memcpy(&type, ent + kEntityType, sizeof(type));
        std::memcpy(&health, ent + kEntityHealth, sizeof(health));
        if (type == kEntityTypeActor && health > 0) {
            alive++;
        }
    }
    if (alive <= 0) {
        return 0;
    }

    int moved = 0;
    int slot = 0;
    const float two_pi = 6.2831853f;
    for (uint32_t i = 0; i < count && slot < alive; ++i) {
        const uintptr_t ent = entity_list_ + (uintptr_t)i * kEntitySize;
        int16_t type = 0;
        int32_t health = 0;
        if (!mem::read(ent + kEntityType, type) || !mem::read(ent + kEntityHealth, health)) {
            continue;
        }
        if (type != kEntityTypeActor || health <= 0) {
            continue;
        }
        /* Distribute the zombies on a ring around the player (72-96 units out)
         * so they do not stack on the player or on each other. Zombie feet sit
         * about 2.5 units below the player origin Z at floor level. Both the
         * origin (+0x18) and the interpolated copy (+0x11C) are written, the
         * same fields Freeze Zombies pins. */
        const float angle = two_pi * (float)slot / (float)alive;
        const float radius = 72.0f + (float)(slot % 2) * 24.0f;
        float pos[3] = { ppos[0] + std::cos(angle) * radius,
                         ppos[1] + std::sin(angle) * radius,
                         ppos[2] - 2.5f };
        if (!std::isfinite(pos[0]) || !std::isfinite(pos[1]) || !std::isfinite(pos[2])) {
            slot++;
            continue;
        }
        if (mem::write_bytes(ent + kEntityPos1, pos, sizeof(pos)) &&
            mem::write_bytes(ent + 0x11C, pos, sizeof(pos))) {
            moved++;
        }
        slot++;
    }
    if (moved > 0) {
        ZM_LOG_INFO("Group zombies: moved %d zombie(s) around the player", moved);
    }
    return moved;
}
