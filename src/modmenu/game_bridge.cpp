/*
 * game_bridge.cpp - Console command submission and memory-backed game access.
 */
#include "game_bridge.hpp"

#include "log.hpp"
#include "memory.hpp"

#include <cstdio>
#include <cstring>

namespace {

/*
 * Byte pattern for Cbuf_AddText in the tested BlackOps.exe builds.
 *
 * Collection Edition build (image base 0x400000, VA 0x0049b930; ships with
 * the DLC maps):
 *
 *   6A 35              push 0x35
 *   E8 xx xx xx xx     call _chkstk
 *   8B 4C 24 0C        mov ecx, [esp+0Ch]      ; text argument
 *   83 C4 04           add esp, 4
 *   8B D1              mov edx, ecx
 *   85 C9              test ecx, ecx
 *   74 1F              jz   ...
 *   8A 01              mov al, [ecx]           ; 'p'/'P' + '0'/'1' routing
 *
 * Legacy 2010 build (VA 0x0050e650) used a slightly different register order:
 *
 *   6A 35 E8 xx xx xx xx 8B 44 24 0C 8A 08 83 C4 04
 *   80 F9 70 74 05 80 F9 50 75 23 8A 48 01 80 F9 30 7C 1B
 *
 * Both signatures are verified unique in their executables; the first one
 * that resolves is used. docs/offset-research.md records the addresses and
 * calling convention (cdecl, client 0, newline-ended command). If neither
 * matches, the console bridge reports unavailable instead of guessing.
 */
const char *const kCbufAddTextPatterns[] = {
    /* Collection Edition / DLC-capable build (2016). */
    "6A 35 E8 ? ? ? ? 8B 4C 24 0C 83 C4 04 8B D1 85 C9 74 1F 8A 01",
    /* Legacy 2010 base-game build. */
    "6A 35 E8 ? ? ? ? 8B 44 24 0C 8A 08 83 C4 04 "
    "80 F9 70 74 05 80 F9 50 75 23 8A 48 01 80 F9 30 7C 1B"
};

void send_virtual_key(WORD vk)
{
    INPUT inputs[2];
    memset(inputs, 0, sizeof(inputs));
    WORD scan = (WORD)MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
    inputs[0].type = INPUT_KEYBOARD;
    inputs[0].ki.wVk = vk;
    inputs[0].ki.wScan = scan;
    inputs[0].ki.dwFlags = 0;
    inputs[1] = inputs[0];
    inputs[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, inputs, sizeof(INPUT));
}

} /* namespace */

void GameBridge::init(ZMConfig *cfg, HWND hwnd)
{
    cfg_ = cfg;
    set_window(hwnd);
    profile_ = signatures::detect();
    sv_cheats_enabled_ = false;
    cbuf_addtext_ = nullptr;

    uintptr_t addr = 0;
    for (const char *pattern : kCbufAddTextPatterns) {
        addr = mem::pattern_scan(pattern);
        if (addr != 0) {
            break;
        }
    }
    if (addr != 0) {
        static_assert(sizeof(cbuf_addtext_) == sizeof(addr), "pointer size mismatch");
        std::memcpy(&cbuf_addtext_, &addr, sizeof(cbuf_addtext_));
        ZM_LOG_INFO("Console bridge: Cbuf_AddText resolved at 0x%08lx (offset 0x%lx)",
                    (unsigned long)addr, (unsigned long)(addr - mem::main_base()));
    } else {
        ZM_LOG_WARN("Console bridge: Cbuf_AddText signature not found; console actions unavailable");
    }
    memory_.resolve();
    jump_boost_.attach(memory_.player_state_base());
    /* Resolve all dvar tunables in the background from startup so a mid-match
     * toggle never has to start the scanning thread with the game live. */
    tunables_.start_resolving();
    ZM_LOG_INFO("GameBridge init: hwnd=%p console_enabled=%d profile_verified=%d",
                (void *)hwnd_, cfg_ != nullptr && cfg_->console_enabled ? 1 : 0,
                profile_.verified ? 1 : 0);
}

void GameBridge::set_window(HWND hwnd)
{
    hwnd_ = hwnd;
}

bool GameBridge::console_available() const
{
    return cfg_ != nullptr && cfg_->console_enabled && cbuf_addtext_ != nullptr;
}

ActionResult GameBridge::execute_console(const std::string &command, bool ensure_cheats)
{
    if (command.empty()) {
        return { false, "Empty console command" };
    }
    if (cfg_ == nullptr || !cfg_->console_enabled) {
        return { false, "Console bridge unavailable: enable Developer console in the launcher and relaunch" };
    }
    if (cbuf_addtext_ == nullptr) {
        return { false, "Console bridge unavailable: Cbuf_AddText signature not found for this build" };
    }

    /* Cheat-flagged commands (god, noclip, give, ...) require sv_cheats 1 on
     * a listen server. Submit it once per session before the first cheat
     * command; UI commands such as pause pass ensure_cheats=false. */
    if (ensure_cheats && command.rfind("sv_cheats", 0) != 0 && !sv_cheats_enabled_) {
        cbuf_addtext_(0, "sv_cheats 1\n");
        sv_cheats_enabled_ = true;
        ZM_LOG_INFO("Console bridge: submitted 'sv_cheats 1'");
    }
    std::string line = command + "\n";
    cbuf_addtext_(0, line.c_str());
    ZM_LOG_INFO("Console bridge: submitted '%s' via Cbuf_AddText", command.c_str());

    /* Level loads rebuild most of the engine heap. Keep the dvar resolver
     * worker out of memory during the transition (see DvarTunables::pause_scan). */
    if (command.rfind("map ", 0) == 0 || command.rfind("devmap ", 0) == 0 ||
        command == "fast_restart" || command == "quick_restart" || command == "restart") {
        tunables_.pause_scan(120000);
    }
    return { true, "Console: " + command };
}

void GameBridge::send_key_tap(unsigned short vk)
{
    send_virtual_key((WORD)vk);
}

/* ------------------------------------------------------------------------- */
/* Memory-backed API                                                         */
/* ------------------------------------------------------------------------- */

uintptr_t GameBridge::resolve_path(const signatures::PointerPath &path) const
{
    if (!path.valid()) {
        return 0;
    }
    uintptr_t base = mem::main_base();
    if (base == 0) {
        return 0;
    }
    uintptr_t addr = base + path.offsets[0];
    for (int i = 1; i < path.count; ++i) {
        uint32_t ptr = 0;
        if (!mem::read(addr, ptr) || ptr < 0x10000 || ptr > 0x7FFFFFFF) {
            return 0;
        }
        addr = (uintptr_t)ptr + path.offsets[i];
        if (addr < 0x10000) {
            return 0;
        }
    }
    return addr;
}

bool GameBridge::can_use_points() const
{
    if (memory_.points_ready()) {
        return true;
    }
    return profile_.verified && profile_.player.valid() && profile_.points_offset != 0;
}

bool GameBridge::points_available() const
{
    return can_use_points();
}

bool GameBridge::read_points(int &out) const
{
    if (memory_.points_ready()) {
        return memory_.read_points(out);
    }
    if (!can_use_points()) {
        return false;
    }
    uintptr_t player = resolve_path(profile_.player);
    if (player == 0) {
        return false;
    }
    int32_t value = 0;
    if (!mem::read(player + profile_.points_offset, value)) {
        return false;
    }
    out = (int)value;
    return true;
}

bool GameBridge::write_points(int value)
{
    if (memory_.points_ready()) {
        return memory_.write_points(value);
    }
    if (!can_use_points()) {
        return false;
    }
    uintptr_t player = resolve_path(profile_.player);
    if (player == 0) {
        return false;
    }
    int32_t v = (int32_t)value;
    return mem::write(player + profile_.points_offset, v);
}

bool GameBridge::round_available() const
{
    if (!profile_.verified) {
        return false;
    }
    if (profile_.round.valid()) {
        return true;
    }
    return profile_.player.valid() && profile_.round_offset != 0;
}

bool GameBridge::read_round(int &out) const
{
    if (!round_available()) {
        return false;
    }
    uintptr_t addr = profile_.round.valid() ? resolve_path(profile_.round) : 0;
    if (addr == 0) {
        uintptr_t player = resolve_path(profile_.player);
        if (player == 0) {
            return false;
        }
        addr = player + profile_.round_offset;
    }
    int32_t value = 0;
    if (!mem::read(addr, value)) {
        return false;
    }
    out = (int)value;
    return true;
}

bool GameBridge::write_round(int value)
{
    if (!round_available()) {
        return false;
    }
    uintptr_t addr = profile_.round.valid() ? resolve_path(profile_.round) : 0;
    if (addr == 0) {
        uintptr_t player = resolve_path(profile_.player);
        if (player == 0) {
            return false;
        }
        addr = player + profile_.round_offset;
    }
    int32_t v = (int32_t)value;
    return mem::write(addr, v);
}

bool GameBridge::position_available() const
{
    if (memory_.position_ready()) {
        return true;
    }
    return profile_.verified && profile_.player.valid() && profile_.position_offset != 0;
}

bool GameBridge::read_position(float out[3]) const
{
    if (memory_.position_ready()) {
        return memory_.read_position(out);
    }
    if (!position_available() || out == nullptr) {
        return false;
    }
    uintptr_t player = resolve_path(profile_.player);
    if (player == 0) {
        return false;
    }
    float pos[3] = {};
    if (!mem::read_bytes(player + profile_.position_offset, pos, sizeof(pos))) {
        return false;
    }
    out[0] = pos[0];
    out[1] = pos[1];
    out[2] = pos[2];
    return true;
}

bool GameBridge::write_position(const float pos[3])
{
    if (memory_.position_ready()) {
        return memory_.write_position(pos);
    }
    if (!position_available() || pos == nullptr) {
        return false;
    }
    uintptr_t player = resolve_path(profile_.player);
    if (player == 0) {
        return false;
    }
    return mem::write_bytes(player + profile_.position_offset, pos, sizeof(float) * 3);
}
