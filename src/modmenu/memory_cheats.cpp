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

constexpr uint32_t kPointsOffset = 0xA0;
constexpr uint32_t kPlayerOriginOffset = 0x24;
constexpr uint32_t kEntitySize = 0x34C;
constexpr uint32_t kEntityPos1 = 0x18;
constexpr uint32_t kEntityType = 0xBE;
constexpr uint32_t kEntityHealth = 0x184;
constexpr uint32_t kEntityMaxHealth = 0x188;
constexpr int16_t kEntityTypeActor = 16;
constexpr uint32_t kMaxEntities = 4096;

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

    /* Entity list for zombie controls. */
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
        /* NOTE: the live wave/round scripts keep their round variable outside
         * the static entity block; the round counter is NOT yet verified, so
         * Round Menu / F8 remain unavailable rather than writing a guess. */
    }

    if (install_ammo_hook()) {
        ammo_ready_ = true;
    }
    return resolved();
}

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

int MemoryCheats::kill_all_zombies()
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
    int killed = 0;
    for (uint32_t i = 0; i < count; ++i) {
        const uint8_t *ent = base + (size_t)i * kEntitySize;
        int16_t type = 0;
        int32_t health = 0;
        std::memcpy(&type, ent + kEntityType, sizeof(type));
        std::memcpy(&health, ent + kEntityHealth, sizeof(health));
        if (type != kEntityTypeActor || health <= 0) {
            continue;
        }
        int32_t zero = 0;
        if (mem::write(entity_list_ + (uintptr_t)i * kEntitySize + kEntityHealth, zero)) {
            killed++;
        }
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
