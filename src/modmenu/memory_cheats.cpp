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

namespace {

const char *const kMoneyPattern = "A3 ? ? ? ? E8 ? ? ? ? 6A 00 A3";
const char *const kPlayerStatePattern =
    "53 68 ? ? ? ? 89 15 ? ? ? ? E8 ? ? ? ?";
const char *const kAmmoHookPattern = "23 D1 89 50 04 C3 8B";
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

bool MemoryCheats::resolve()
{
    points_ready_ = false;
    position_ready_ = false;
    ammo_ready_ = false;
    money_ptr_var_ = 0;
    player_origin_addr_ = 0;
    entity_list_ = 0;
    entity_count_ = 0;
    g_damage_ = nullptr;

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
        player_origin_addr_ = pstate_base + kPlayerOriginOffset;
        position_ready_ = true;
        ZM_LOG_INFO("MemoryCheats: player origin at 0x%08lx", (unsigned long)player_origin_addr_);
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

    /* G_Damage is used by Kill All so deaths go through the engine's normal
     * damage pipeline (script death events, kill counter, round advance). */
    const uintptr_t gdamage = mem::pattern_scan(kGDamagePattern);
    if (gdamage != 0) {
        g_damage_ = reinterpret_cast<GDamageFn>(gdamage);
        ZM_LOG_INFO("MemoryCheats: G_Damage at 0x%08lx", (unsigned long)gdamage);
    } else {
        ZM_LOG_WARN("MemoryCheats: G_Damage pattern not found; Kill All unavailable");
    }

    if (install_ammo_hook()) {
        ammo_ready_ = true;
    }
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
        g_damage_(ent, player_entity, player_entity, dir, point, 100000000,
                  0, 0, -1, 0, 0, 0, 0);
        killed++;
    }
    return killed;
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
    return 0; /* optional; not exposed in the menu yet */
}
