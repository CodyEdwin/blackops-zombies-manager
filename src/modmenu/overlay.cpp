/*
 * overlay.cpp - In-game Dear ImGui overlay lifecycle and Present/Reset hooks.
 *
 * Initialisation is lazy: the first Present call after the vtable hook fires
 * finds the game window, creates the ImGui context, loads config/hotkeys,
 * subclasses the window procedure and registers the Win32 + DX9 backends.
 * All ImGui calls happen on the render thread inside on_present().
 */
#include "overlay.hpp"

#include <xinput.h>

#include "imgui.h"
#include "imgui_impl_dx9.h"
#include "imgui_impl_win32.h"

#include "aimbot.hpp"
#include "chams.hpp"
#include "cheats.hpp"
#include "config.hpp"
#include "esp.hpp"
#include "font_resources.h"
#include "game_bridge.hpp"
#include "game_modes.hpp"
#include "hotkeys.hpp"
#include "lobby.hpp"
#include "log.hpp"
#include "memory.hpp"
#include "mod_menu.hpp"
#include "overlay_fonts.hpp"
#include "world.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <memory>
#include <string>
#include <vector>

/* imgui_impl_win32.h intentionally leaves this declaration commented out so
 * it does not pull <windows.h> into every user. Copy it here (matching the
 * C++ linkage used by imgui_impl_win32.cpp). */
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg,
                                                             WPARAM wParam, LPARAM lParam);

namespace overlay {

namespace {

struct AppState {
    bool imgui_ready = false;
    HWND hwnd = nullptr;
    WNDPROC old_wndproc = nullptr;
    bool show_menu = false;
    bool screenshot_requested = false;
    int autoshot_count = 0;
    DWORD autoshot_last_ms = 0;
    /* Button/key state tracked from the game window's own messages (reliable
     * under Wine; GetAsyncKeyState can stay stale after missed releases). */
    bool rmb_down = false;
    bool v_down = false;
    bool key_down[256] = {};
    /* Rolling per-frame input/camera trace (about 3 s at 60 fps) printed by
     * the diagnostic snapshot to catch flicker between frames. */
    static constexpr int kTraceLen = 180;
    struct FrameTrace {
        DWORD ms;
        float yaw;
        float pitch;
        unsigned char rmb;
        unsigned char aim;
        unsigned char target;
        unsigned char fg;
        unsigned char zombies;
    };
    FrameTrace trace[kTraceLen] = {};
    int trace_pos = 0;
    bool cursor_released = false;
    bool menu_pause_sent = false;
    bool prev_toggle_gesture = false;
    /* Stock frontend suppression: while the lobby is up the back buffer is
     * cleared before our menu is drawn so no stock frontend pixels remain. */
    bool frontend_cleared_logged = false;
    /* Diagnostic: keep suppression active but skip drawing the lobby, so a
     * screenshot proves the stock frontend is really gone (blank screen). */
    bool diag_blank_lobby = false;
    /* Native-menu testing: skip creating the ImGui lobby so the stock
     * frontend (with native menu overrides from patch.ff) shows through. */
    bool no_lobby = false;

    ZMConfig cfg;
    HotkeyManager hotkeys;
    GameBridge bridge;
    GameWorld world;
    Aimbot aimbot;
    Esp esp;
    std::unique_ptr<Cheats> cheats;
    std::unique_ptr<ModMenu> menu;
    /* In-game "BLACK OPS ZOMBIES" lobby (used instead of the launcher's
     * auto-map flow whenever the game was not started straight into a map). */
    std::unique_ptr<LobbyMenu> lobby;

    /* Auto-map state (ZOMBIES_MANAGER_START_MAP from the launcher). */
    std::string auto_map;
    bool auto_done = false;
    int auto_stage = 0;
    DWORD auto_since = 0;

    /* Game mode runtime (rules from the selected game_modes entry). */
    bool gm_kill_init = false;
    uint32_t gm_last_kill_seq = 0;
    int gm_kills = 0;          /* kills in the current map */
    int gm_reward_index = 0;   /* next rung of a "next_weapon" ladder */
    DWORD gm_hunger_ms = 0;    /* last hunger tick */
    std::string gm_map;        /* mapname the runtime counters belong to */
    std::string gm_weapon;     /* last weapon handed out by a kill reward */
};

AppState g_app;
FontSet g_fonts;

/* True while the in-game zombies lobby is on screen and should own input. */
bool lobby_ui_active()
{
    return g_app.lobby != nullptr && g_app.imgui_ready && g_app.lobby->input_active();
}

/* Resolved once by find_mapname_dvar(): dvar struct of the engine's "mapname"
 * dvar (type 7 string). Its value is "frontend" while the stock main menu is
 * up and the map id ("zombie_theater", ...) while a level is running. */
uintptr_t g_mapname_dvar = 0;
bool g_mapname_scanned = false;

uintptr_t find_mapname_dvar()
{
    if (g_mapname_scanned) {
        return g_mapname_dvar;
    }
    g_mapname_scanned = true;
    /* Candidate VAs of the "mapname" string literal in the exe .rdata (the
     * dvar name is one of them; the others are unrelated script strings). */
    static const uint32_t kNameVas[] = { 0x9AE25C, 0x9A5287, 0x9C3CB3, 0xA04433, 0xA0B9A6 };
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    uintptr_t cursor = (uintptr_t)si.lpMinimumApplicationAddress;
    const uintptr_t limit = (uintptr_t)si.lpMaximumApplicationAddress;
    std::vector<unsigned char> buffer(64 * 1024);
    for (; cursor < limit && g_mapname_dvar == 0; cursor += si.dwAllocationGranularity) {
        MEMORY_BASIC_INFORMATION mbi;
        if (VirtualQuery((LPCVOID)cursor, &mbi, sizeof(mbi)) == 0) {
            break;
        }
        const uintptr_t base = (uintptr_t)mbi.BaseAddress;
        const uintptr_t end = base + mbi.RegionSize;
        const DWORD prot = mbi.Protect;
        const bool writable =
            (prot & (PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) != 0;
        if (mbi.State != MEM_COMMIT || !writable || (prot & PAGE_GUARD) != 0) {
            continue;
        }
        for (uintptr_t pos = base; pos + 4 <= end; pos += buffer.size()) {
            const DWORD want = (DWORD)((end - pos) < buffer.size() ? (end - pos) : buffer.size());
            SIZE_T got = 0;
            if (!ReadProcessMemory(GetCurrentProcess(), (LPCVOID)pos, buffer.data(), want, &got) ||
                got < 4) {
                break;
            }
            const uint32_t *dw = reinterpret_cast<const uint32_t *>(buffer.data());
            const size_t count = (size_t)got / 4;
            for (size_t k = 0; k < count; ++k) {
                uint32_t target = dw[k];
                bool is_name = false;
                for (uint32_t nva : kNameVas) {
                    if (target == nva) {
                        is_name = true;
                        break;
                    }
                }
                if (!is_name) {
                    continue;
                }
                const uintptr_t cand = pos + k * 4;
                uint32_t defstr = 0, hash = 0, type = 0, pad = 0, sptr = 0;
                if (mem::read(cand + 4, defstr) && mem::read(cand + 8, hash) &&
                    mem::read(cand + 0x10, type) && mem::read(cand + 0x14, pad) &&
                    mem::read(cand + 0x18, sptr) && hash != 0 && type == 7 &&
                    (pad & 0xFFFFFF00u) == 0 && defstr >= 0x400000u && defstr < 0x8000000u &&
                    sptr >= 0x10000u) {
                    char probe[16] = {};
                    SIZE_T rd = 0;
                    if (ReadProcessMemory(GetCurrentProcess(), (LPCVOID)sptr, probe, sizeof(probe) - 1,
                                          &rd) && rd > 0) {
                        g_mapname_dvar = cand;
                        ZM_LOG_INFO("Map state: mapname dvar at 0x%08lx",
                                    (unsigned long)cand);
                        return g_mapname_dvar;
                    }
                }
            }
        }
    }
    if (g_mapname_dvar == 0) {
        ZM_LOG_WARN("Map state: mapname dvar not found; lobby keeps manual fallback");
    }
    return g_mapname_dvar;
}

/* Current engine map name ("frontend" in the stock menu, the map id in game). */
bool read_mapname(std::string &out)
{
    out.clear();
    if (find_mapname_dvar() == 0) {
        return false;
    }
    uint32_t sptr = 0;
    if (!mem::read(g_mapname_dvar + 0x18, sptr) || sptr < 0x10000u) {
        return false;
    }
    char buf[64] = {};
    SIZE_T got = 0;
    if (!ReadProcessMemory(GetCurrentProcess(), (LPCVOID)(uintptr_t)sptr, buf, sizeof(buf) - 1,
                           &got) || got == 0) {
        return false;
    }
    buf[got] = '\0';
    out = buf;
    return true;
}

/*
 * Compact in-game perk badges drawn over the bottom-left of the viewport while
 * the lobby is closed. The script-driven HUD icons belong to the GSC give_perk
 * flow, which cannot be invoked from C++; these badges mirror the active engine
 * perk bits so granted perks stay visible during play.
 */
void draw_perk_badges()
{
    static const char *const kLabels[] = { "JUG", "SPD", "QR", "DT", "STA", "PHD", "MK", "DS" };
    static const ImU32 kColors[] = {
        IM_COL32(196, 30, 34, 235),  /* Juggernog */
        IM_COL32(34, 150, 72, 235),  /* Speed Cola */
        IM_COL32(40, 110, 200, 235), /* Quick Revive */
        IM_COL32(214, 120, 24, 235), /* Double Tap */
        IM_COL32(196, 164, 24, 235), /* Stamin-Up */
        IM_COL32(140, 60, 190, 235), /* PhD Flopper */
        IM_COL32(30, 160, 160, 235), /* Mule Kick */
        IM_COL32(200, 70, 140, 235), /* Deadshot */
    };
    constexpr int count = 8;
    bool active[count];
    int active_count = 0;
    for (int i = 0; i < count; ++i) {
        active[i] = g_app.bridge.has_perk(i);
        if (active[i]) {
            active_count++;
        }
    }
    if (active_count == 0) {
        return;
    }

    const ImGuiIO &io = ImGui::GetIO();
    const float badge_w = 46.0f;
    const float badge_h = 24.0f;
    const float gap = 6.0f;
    const float x0 = 28.0f;
    const float y = io.DisplaySize.y - badge_h - 54.0f;
    ImDrawList *dl = ImGui::GetBackgroundDrawList();
    ImFont *font = g_fonts.small;
    if (font != nullptr) {
        ImGui::PushFont(font);
    }
    float x = x0;
    for (int i = 0; i < count; ++i) {
        if (!active[i]) {
            continue;
        }
        dl->AddRectFilled(ImVec2(x, y), ImVec2(x + badge_w, y + badge_h), kColors[i], 5.0f);
        dl->AddRect(ImVec2(x, y), ImVec2(x + badge_w, y + badge_h), IM_COL32(0, 0, 0, 190),
                    5.0f, 0, 1.5f);
        const ImVec2 ts = ImGui::CalcTextSize(kLabels[i]);
        dl->AddText(ImVec2(x + (badge_w - ts.x) * 0.5f, y + (badge_h - ts.y) * 0.5f),
                    IM_COL32(255, 255, 255, 255), kLabels[i]);
        x += badge_w + gap;
    }
    if (font != nullptr) {
        ImGui::PopFont();
    }
}

/*
 * In-game instruction / test checklist panel (config [guide]). Shown top-left
 * while playing; read-only (NoInputs) so it never steals the mouse or keys.
 * Steps in guide_text are separated by '|'. Used to guide live tests without
 * opening the lobby.
 */
int zombies_on_screen(const WorldState &ws, int *first_index);

/* Small top-centre status pill for active data-driven game modes
 * ("DAYZ SURVIVAL · HP 92/100 · KILLS 3 · MP5K"). Drawn on the foreground
 * draw list inside the existing ImGui frame. */
void draw_mode_hud(const GameModeInfo &gm)
{
    if (gm.id == "standard") {
        return;
    }
    ImGuiIO &io = ImGui::GetIO();
    ImFont *f = overlay::fonts().small;
    if (f == nullptr) {
        f = ImGui::GetFont();
    }
    if (f == nullptr) {
        return;
    }
    int hp = 0;
    int mhp = 0;
    g_app.bridge.player_health(hp, mhp);
    char weapon[64] = {};
    if (!g_app.gm_weapon.empty()) {
        int wc = 0;
        const WeaponOption *wl = Cheats::weapons(wc);
        const char *label = g_app.gm_weapon.c_str();
        for (int i = 0; i < wc; ++i) {
            if (g_app.gm_weapon == wl[i].id) {
                label = wl[i].label;
                break;
            }
        }
        std::snprintf(weapon, sizeof(weapon), "  ·  %s", label);
    }
    char buf[240];
    if (mhp > 0) {
        std::snprintf(buf, sizeof(buf), "%s  ·  HP %d/%d  ·  KILLS %d%s", gm.name.c_str(), hp, mhp,
                      g_app.gm_kills, weapon);
    } else {
        std::snprintf(buf, sizeof(buf), "%s  ·  KILLS %d%s", gm.name.c_str(), g_app.gm_kills, weapon);
    }
    char ubuf[240];
    size_t k = 0;
    for (const char *p = buf; *p != '\0' && k + 1 < sizeof(ubuf); ++p) {
        ubuf[k++] = (char)std::toupper((unsigned char)*p);
    }
    ubuf[k] = '\0';
    float fs = 16.0f * (io.DisplaySize.y / 900.0f);
    if (fs < 11.0f) {
        fs = 11.0f;
    }
    const ImVec2 ts = f->CalcTextSizeA(fs, FLT_MAX, 0.0f, ubuf);
    const ImVec2 pos((io.DisplaySize.x - ts.x) * 0.5f, 10.0f);
    ImDrawList *dl = ImGui::GetForegroundDrawList();
    dl->AddRectFilled(ImVec2(pos.x - 16.0f, pos.y - 5.0f),
                      ImVec2(pos.x + ts.x + 12.0f, pos.y + ts.y + 5.0f), IM_COL32(12, 9, 7, 205));
    dl->AddRectFilled(ImVec2(pos.x - 16.0f, pos.y - 5.0f), ImVec2(pos.x - 12.0f, pos.y + ts.y + 5.0f),
                      IM_COL32(246, 148, 28, 255));
    dl->AddText(f, fs, pos, IM_COL32(238, 226, 206, 255), ubuf);
}

bool guide_panel_active()
{
    /* Hidden while the mod menu or the BLACK OPS ZOMBIES lobby is on screen
     * so the panel never overlaps a menu. */
    return g_app.cfg.guide_enabled && !g_app.show_menu && !lobby_ui_active() &&
           !(g_app.cfg.guide_title.empty() && g_app.cfg.guide_text.empty());
}

void draw_guide_panel()
{
    const ZMConfig &cfg = g_app.cfg;
    const ImGuiIO &io = ImGui::GetIO();
    const float disp_scale = (io.DisplaySize.y > 1.0f) ? (io.DisplaySize.y / 900.0f) : 1.0f;
    float s = (float)cfg.overlay_scale * disp_scale;
    if (s < 0.55f) {
        s = 0.55f;
    }
    ImGui::SetNextWindowPos(ImVec2(22.0f * s, 22.0f * s), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.0f); /* use the explicit WindowBg color below */
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.04f, 0.04f, 0.05f, 0.88f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.96f, 0.25f, 0.25f, 0.95f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.92f, 0.92f, 0.92f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 6.0f * s);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f * s, 12.0f * s));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.5f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.0f * s, 5.0f * s));
    if (ImGui::Begin("##zm_guide", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs |
                         ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav)) {
        if (!cfg.guide_title.empty()) {
            if (g_fonts.ui != nullptr) {
                ImGui::PushFont(g_fonts.ui);
            }
            ImGui::TextColored(ImVec4(1.0f, 0.82f, 0.30f, 1.0f), "%s", cfg.guide_title.c_str());
            if (g_fonts.ui != nullptr) {
                ImGui::PopFont();
            }
        }
        if (g_fonts.small != nullptr) {
            ImGui::PushFont(g_fonts.small);
        }
        ImGui::PushTextWrapPos(390.0f * s);
        size_t start = 0;
        while (!cfg.guide_text.empty() && start <= cfg.guide_text.size()) {
            const size_t bar = cfg.guide_text.find('|', start);
            const std::string line = (bar == std::string::npos)
                                         ? cfg.guide_text.substr(start)
                                         : cfg.guide_text.substr(start, bar - start);
            if (!line.empty()) {
                ImGui::TextWrapped("%s", line.c_str());
            }
            if (bar == std::string::npos) {
                break;
            }
            start = bar + 1;
        }
        ImGui::PopTextWrapPos();
        const std::string shot_key = g_app.hotkeys.binding(ZM_ACTION_SCREENSHOT);
        if (!shot_key.empty()) {
            ImGui::TextDisabled("Screenshot: press  %s", shot_key.c_str());
        }
        if (cfg.guide_status) {
            const WorldState &ws = g_app.world.state();
            const int on_screen = zombies_on_screen(ws, nullptr);
            ImGui::TextColored(ImVec4(0.55f, 0.95f, 0.70f, 1.0f),
                               "STATUS  zombies=%d  on_screen=%d  chams_tex=%d  pen=%d  menu=%s",
                               (int)ws.zombies.size(), on_screen, chams::learned_count(),
                               g_app.bridge.tunables().live_int("penetrationCount"),
                               g_app.show_menu ? "open" : "closed");
        }
        if (g_fonts.small != nullptr) {
            ImGui::PopFont();
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(4);
    ImGui::PopStyleColor(3);
}

/*
 * EnCoRe-style toggle gesture: aim down sights and press the knife/melee
 * button. On an Xbox controller that is hold LT + click R3 (right stick) —
 * the BO1 default bindings (BUTTON_RSTICK "+melee"). On keyboard/mouse it is
 * hold right mouse button (ADS) + V (knife) — the user asked for this
 * gesture to stay, so the mod menu opens by aiming and knifing.
 */
bool detect_toggle_gesture()
{
    /* Only react while the game itself owns the foreground. Otherwise typing
     * or using shortcuts in other apps (RMB + V) would toggle the lobby. */
    HWND fg = GetForegroundWindow();
    if (fg == nullptr) {
        return false;
    }
    if (fg != g_app.hwnd && GetAncestor(fg, GA_ROOT) != g_app.hwnd) {
        return false;
    }
    bool ads = false;
    bool knife = false;

    XINPUT_STATE state;
    memset(&state, 0, sizeof(state));
    for (DWORD i = 0; i < XUSER_MAX_COUNT; ++i) {
        if (XInputGetState(i, &state) == ERROR_SUCCESS) {
            if (state.Gamepad.bLeftTrigger > 64) {
                ads = true;
            }
            if ((state.Gamepad.wButtons & XINPUT_GAMEPAD_RIGHT_THUMB) != 0) {
                knife = true;
            }
            break;
        }
    }
    if (g_app.rmb_down && g_app.v_down) {
        ads = true;
        knife = true;
    }
    return ads && knife;
}

/* ------------------------------------------------------------------------- */
/* Window helpers                                                            */
/* ------------------------------------------------------------------------- */

bool title_looks_like_game(const wchar_t *title)
{
    if (title == nullptr || title[0] == L'\0') {
        return false;
    }
    wchar_t lower[512];
    size_t len = wcslen(title);
    if (len >= sizeof(lower) / sizeof(lower[0])) {
        len = sizeof(lower) / sizeof(lower[0]) - 1;
    }
    for (size_t i = 0; i < len; ++i) {
        lower[i] = (wchar_t)towlower(title[i]);
    }
    lower[len] = L'\0';
    return wcsstr(lower, L"call of duty") != nullptr ||
           wcsstr(lower, L"blackops") != nullptr ||
           wcsstr(lower, L"black ops") != nullptr;
}

struct WindowSearch {
    DWORD process_id;
    HWND best;
    LONG best_area;
};

BOOL CALLBACK enum_windows_cb(HWND hwnd, LPARAM lparam)
{
    WindowSearch *search = reinterpret_cast<WindowSearch *>(lparam);
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid != search->process_id || !IsWindowVisible(hwnd)) {
        return TRUE;
    }
    wchar_t title[512];
    GetWindowTextW(hwnd, title, (int)(sizeof(title) / sizeof(title[0])));
    RECT rect;
    GetClientRect(hwnd, &rect);
    LONG area = (rect.right - rect.left) * (rect.bottom - rect.top);
    if (title_looks_like_game(title)) {
        if (search->best == nullptr || area > search->best_area) {
            search->best = hwnd;
            search->best_area = area;
        }
    }
    return TRUE;
}

HWND find_game_window(DWORD preferred_pid = 0)
{
    WindowSearch search;
    search.process_id = preferred_pid != 0 ? preferred_pid : GetCurrentProcessId();
    search.best = nullptr;
    search.best_area = 0;
    EnumWindows(enum_windows_cb, reinterpret_cast<LPARAM>(&search));
    return search.best;
}

bool is_input_message(UINT msg)
{
    switch (msg) {
    case WM_KEYDOWN:
    case WM_KEYUP:
    case WM_SYSKEYDOWN:
    case WM_SYSKEYUP:
    case WM_CHAR:
    case WM_DEADCHAR:
    case WM_SYSCHAR:
    case WM_SYSDEADCHAR:
    case WM_MOUSEMOVE:
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_LBUTTONDBLCLK:
    case WM_RBUTTONDOWN:
    case WM_RBUTTONUP:
    case WM_RBUTTONDBLCLK:
    case WM_MBUTTONDOWN:
    case WM_MBUTTONUP:
    case WM_MBUTTONDBLCLK:
    case WM_XBUTTONDOWN:
    case WM_XBUTTONUP:
    case WM_XBUTTONDBLCLK:
    case WM_MOUSEWHEEL:
    case WM_MOUSEHWHEEL:
    case WM_INPUT:
        return true;
    default:
        return false;
    }
}

void on_hotkey(ZmActionId id);

LRESULT CALLBACK overlay_wndproc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
    /* Track right-mouse and V state from window messages; used for the ADS-only
     * aimbot gate and the ADS + knife lobby gesture. */
    if (msg == WM_RBUTTONDOWN) {
        g_app.rmb_down = true;
    } else if (msg == WM_RBUTTONUP) {
        g_app.rmb_down = false;
    } else if (msg == WM_KEYDOWN && wparam == 'V') {
        g_app.v_down = true;
    } else if (msg == WM_KEYUP && wparam == 'V') {
        g_app.v_down = false;
    } else if (msg == WM_KILLFOCUS) {
        g_app.rmb_down = false;
        g_app.v_down = false;
        memset(g_app.key_down, 0, sizeof(g_app.key_down));
    }

    /* While the BLACK OPS ZOMBIES lobby is on screen the stock frontend is
     * hidden behind our full-screen menu: every input message goes to ImGui
     * and nothing reaches the game (no hotkey dispatch, no accidental clicks
     * on the stock menu underneath). */
    if (lobby_ui_active()) {
        if (msg == WM_SETCURSOR) {
            SetCursor(LoadCursorW(nullptr, IDC_ARROW));
            return TRUE;
        }
        ImGui_ImplWin32_WndProcHandler(hwnd, msg, wparam, lparam);
        if (is_input_message(msg)) {
            return 0; /* consume press AND release: the game menu must stay idle */
        }
        return CallWindowProcW(g_app.old_wndproc, hwnd, msg, wparam, lparam);
    }

    /* Hotkey capture gets first refusal on all input. */
    if (g_app.hotkeys.capturing()) {
        if (g_app.hotkeys.handle_capture_message(msg, wparam, lparam)) {
            return 0;
        }
    }

    /* Pause menu takeover: in a live match Escape opens/closes our ImGui menu
     * and is consumed, so the engine never opens its stock pause menu. */
    if ((msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN) && wparam == VK_ESCAPE &&
        !g_app.key_down[VK_ESCAPE]) {
        g_app.key_down[VK_ESCAPE] = true;
        if (g_app.show_menu) {
            g_app.show_menu = false;
            ZM_LOG_INFO("Pause menu: Escape closed the ImGui menu (stock pause suppressed)");
            return 0;
        }
        const bool in_match = g_app.lobby != nullptr && g_app.world.state().valid;
        if (in_match) {
            g_app.show_menu = true;
            if (g_app.menu) {
                g_app.menu->on_menu_opened();
            }
            ZM_LOG_INFO("Pause menu: Escape opened the ImGui menu (stock pause suppressed)");
            return 0;
        }
    }

    /* Message-based hotkey dispatch: works on key-down regardless of whether
     * GetAsyncKeyState polling catches the tap under Wine. */
    if (msg == WM_KEYUP || msg == WM_SYSKEYUP) {
        g_app.key_down[(unsigned)wparam & 0xFF] = false;
    }
    if (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN || msg == WM_XBUTTONDOWN ||
        msg == WM_MBUTTONDOWN || msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN) {
        /* Filter auto-repeat ourselves: Wine does not always set the repeat
         * bit in lparam, which made holding a hotkey fire it every repeat. */
        bool is_repeat = false;
        if (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN) {
            const unsigned kv = (unsigned)wparam & 0xFF;
            is_repeat = g_app.key_down[kv] || ((lparam & (1 << 30)) != 0);
            g_app.key_down[kv] = true;
        }
        if (!is_repeat) {
            int vk = 0;
            if (msg == WM_XBUTTONDOWN) {
                vk = (GET_XBUTTON_WPARAM(wparam) == XBUTTON1) ? VK_XBUTTON1 : VK_XBUTTON2;
            } else if (msg == WM_MBUTTONDOWN) {
                vk = VK_MBUTTON;
            } else if (msg == WM_LBUTTONDOWN) {
                vk = VK_LBUTTON;
            } else if (msg == WM_RBUTTONDOWN) {
                vk = VK_RBUTTON;
            } else {
                vk = (int)wparam;
            }
            bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
            bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
            ZmActionId id = g_app.hotkeys.find_matching(vk, ctrl, alt, shift);
            if (id != ZM_ACTION_COUNT) {
                bool typing = g_app.show_menu && ImGui::GetCurrentContext() != nullptr &&
                              ImGui::GetIO().WantTextInput;
                if (!(typing && id != ZM_ACTION_TOGGLE_MENU)) {
                    on_hotkey(id);
                    return 0; /* consume the hotkey so the game does not also react */
                }
            }
        }
    }

    if (g_app.show_menu && g_app.imgui_ready) {
        if (msg == WM_SETCURSOR) {
            SetCursor(LoadCursorW(nullptr, IDC_ARROW));
            return TRUE;
        }
        ImGui_ImplWin32_WndProcHandler(hwnd, msg, wparam, lparam);
        if (is_input_message(msg)) {
            /* Let key/button RELEASE messages reach the game even while the
             * menu is open. The game saw the matching press before the menu
             * opened (for example right mouse for ADS while the ADS+knife
             * gesture opened the lobby); swallowing the release leaves the
             * game thinking the button is still held -> stuck ADS / stuck
             * movement after the menu closes. */
            const bool release_msg =
                msg == WM_KEYUP || msg == WM_SYSKEYUP || msg == WM_LBUTTONUP ||
                msg == WM_RBUTTONUP || msg == WM_MBUTTONUP || msg == WM_XBUTTONUP;
            if (!release_msg) {
                return 0; /* capture press input so the game does not react */
            }
        }
    }
    return CallWindowProcW(g_app.old_wndproc, hwnd, msg, wparam, lparam);
}

/* ------------------------------------------------------------------------- */
/* Cursor / focus helpers                                                    */
/* ------------------------------------------------------------------------- */

void update_cursor(bool show)
{
    if (show) {
        ClipCursor(nullptr);
        if (!g_app.cursor_released) {
            while (ShowCursor(TRUE) < 0) {
                /* release all hides performed by the game */
            }
            g_app.cursor_released = true;
        }
    } else if (g_app.cursor_released) {
        while (ShowCursor(FALSE) >= 0) {
            /* restore hidden cursor state for fullscreen gameplay */
        }
        g_app.cursor_released = false;
    }
}

/* ------------------------------------------------------------------------- */
/* Initialisation                                                            */
/* ------------------------------------------------------------------------- */

std::string wide_to_utf8(const wchar_t *wide)
{
    if (wide == nullptr || wide[0] == L'\0') {
        return std::string();
    }
    int need = WideCharToMultiByte(CP_UTF8, 0, wide, -1, nullptr, 0, nullptr, nullptr);
    if (need <= 0) {
        return std::string();
    }
    std::string out((size_t)need, '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide, -1, &out[0], need, nullptr, nullptr);
    if (!out.empty() && out.back() == '\0') {
        out.pop_back();
    }
    return out;
}

/* Add a TTF already compiled into the DLL as an RCDATA resource. The resource
 * memory lives for the lifetime of the process, so the atlas must not free it. */
ImFont *add_embedded_font(ImGuiIO &io, int resource_id, float size, const char *name)
{
    /* FindResource(NULL, ...) would search the game EXE, not this DLL, so
     * resolve the module that contains this function first. */
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(
                                reinterpret_cast<const void *>(&add_embedded_font)),
                            &module)) {
        return nullptr;
    }
    HRSRC res = FindResourceW(module, MAKEINTRESOURCEW(resource_id), RT_RCDATA);
    if (res == nullptr) {
        return nullptr;
    }
    DWORD bytes = SizeofResource(module, res);
    HGLOBAL handle = LoadResource(module, res);
    void *data = handle != nullptr ? LockResource(handle) : nullptr;
    if (data == nullptr || bytes == 0) {
        return nullptr;
    }
    ImFontConfig cfg;
    cfg.FontDataOwnedByAtlas = false;
    cfg.OversampleH = 2;
    cfg.OversampleV = 1;
    cfg.PixelSnapH = true;
    snprintf(cfg.Name, sizeof(cfg.Name), "%s", name);
    return io.Fonts->AddFontFromMemoryTTF(data, (int)bytes, size, &cfg);
}

/* Try the first existing TTF from a list of Wine/Windows paths. */
ImFont *add_first_available_font(ImGuiIO &io, const char *const *paths, size_t count,
                                 float size, const char *name)
{
    for (size_t i = 0; i < count; ++i) {
        if (GetFileAttributesA(paths[i]) == INVALID_FILE_ATTRIBUTES) {
            continue;
        }
        ImFontConfig cfg;
        cfg.OversampleH = 2;
        cfg.OversampleV = 1;
        cfg.PixelSnapH = true;
        snprintf(cfg.Name, sizeof(cfg.Name), "%s", name);
        if (io.Fonts->AddFontFromFileTTF(paths[i], size, &cfg) != nullptr) {
            ZM_LOG_INFO("Loaded font: %s", paths[i]);
            return io.Fonts->Fonts.back();
        }
    }
    return nullptr;
}

void load_fonts()
{
    ImGuiIO &io = ImGui::GetIO();
    g_fonts = FontSet();

    /* Base sizes are tuned for a 900p display (the reference capture is
     * 640x360, i.e. exactly 1/2.5 of 1600x900). Scale the pixel sizes with the
     * desktop height so the proportions hold on 1080p/1440p/4K screens;
     * cfg.overlay_scale is applied on top via FontGlobalScale in the style. */
    float screen_h = (float)GetSystemMetrics(SM_CYSCREEN);
    if (screen_h < 360.0f) {
        screen_h = 900.0f;
    }
    float res_scale = screen_h / 900.0f;
    if (res_scale < 0.5f) {
        res_scale = 0.5f;
    }
    if (res_scale > 4.0f) {
        res_scale = 4.0f;
    }

    const bool classic = (g_app.cfg.theme == "reddot");

    /* 0. Classic lobby theme: bundled Alegreya Sans (embedded RCDATA) matches
     *    the EnCoReV8 reference typography. Sizes verified against the video:
     *    title 28px bold, list rows 24px regular, form controls 17px regular. */
    if (classic) {
        g_fonts.title = add_embedded_font(io, IDR_FONT_UI_BOLD, 28.0f * res_scale,
                                          "zm_title");
        g_fonts.ui = add_embedded_font(io, IDR_FONT_UI_REGULAR, 24.0f * res_scale,
                                       "zm_ui");
        g_fonts.small = add_embedded_font(io, IDR_FONT_UI_REGULAR, 17.0f * res_scale,
                                          "zm_small");
        if (g_fonts.title != nullptr && g_fonts.ui != nullptr && g_fonts.small != nullptr) {
            ZM_LOG_INFO("Loaded embedded lobby fonts: Alegreya Sans 28/24/17 @%.2fx (screen %.0fpx)",
                        res_scale, screen_h);
            return;
        }
    }

    /* 1. Explicit font override from the environment (manager may set this). */
    wchar_t env_font[2048];
    DWORD env_len = GetEnvironmentVariableW(L"ZOMBIES_MANAGER_FONT", env_font,
                                            (DWORD)(sizeof(env_font) / sizeof(env_font[0])));
    if (env_len > 0 && env_len < sizeof(env_font) / sizeof(env_font[0])) {
        std::string path = wide_to_utf8(env_font);
        const char *env_paths[] = { path.c_str() };
        if (GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES) {
            ImFont *font = add_first_available_font(io, env_paths, 1, 16.0f, "zm_env");
            if (font != nullptr) {
                g_fonts.title = font;
                g_fonts.ui = font;
                g_fonts.small = font;
                return;
            }
        }
    }

    /* 2. Classic fallback when the embedded resources are unavailable: Wine's
     *    bundled Tahoma (regular + bold) keeps the humanist sans look. */
    if (classic) {
        const char *tahoma_bold[] = {
            "Z:\\usr\\share\\wine\\fonts\\tahomabd.ttf",
            "C:\\windows\\Fonts\\tahomabd.ttf"
        };
        const char *tahoma_reg[] = {
            "Z:\\usr\\share\\wine\\fonts\\tahoma.ttf",
            "C:\\windows\\Fonts\\tahoma.ttf"
        };
        g_fonts.title = add_first_available_font(io, tahoma_bold, 2, 26.0f * res_scale, "zm_title");
        g_fonts.ui = add_first_available_font(io, tahoma_reg, 2, 22.0f * res_scale, "zm_ui");
        g_fonts.small = add_first_available_font(io, tahoma_reg, 2, 16.0f * res_scale, "zm_small");
        if (g_fonts.title != nullptr && g_fonts.ui != nullptr && g_fonts.small != nullptr) {
            return;
        }
    }

    /* 3. Prefer JetBrains Mono Nerd Font from the Linux host (Wine Z: drive)
     *    or from the prefix's Windows font folder. */
    const char *jetbrains_paths[] = {
        "Z:\\usr\\share\\fonts\\TTF\\JetBrainsMonoNerdFont-Regular.ttf",
        "Z:\\usr\\share\\fonts\\truetype\\JetBrainsMonoNerdFont-Regular.ttf",
        "C:\\windows\\Fonts\\JetBrainsMonoNerdFont-Regular.ttf",
        "C:\\windows\\Fonts\\JetBrainsMonoNerdFontMono-Regular.ttf"
    };
    const char *jetbrains_bold_paths[] = {
        "Z:\\usr\\share\\fonts\\TTF\\JetBrainsMonoNerdFont-Bold.ttf",
        "Z:\\usr\\share\\fonts\\truetype\\JetBrainsMonoNerdFont-Bold.ttf",
        "C:\\windows\\Fonts\\JetBrainsMonoNerdFont-Bold.ttf"
    };
    ImFont *ui = add_first_available_font(io, jetbrains_paths, 4, 16.0f, "zm_ui");
    if (ui != nullptr) {
        g_fonts.ui = ui;
        g_fonts.small = ui;
        ImFont *bold = add_first_available_font(io, jetbrains_bold_paths, 3, 17.0f, "zm_title");
        g_fonts.title = bold != nullptr ? bold : ui;
        return;
    }

    /* 4. Common Linux fallbacks by path. */
    const char *linux_fonts[] = {
        "Z:\\usr\\share\\fonts\\TTF\\DejaVuSans.ttf",
        "Z:\\usr\\share\\fonts\\truetype\\dejavu\\DejaVuSans.ttf",
        "Z:\\usr\\share\\fonts\\truetype\\liberation\\LiberationSans-Regular.ttf",
        "Z:\\usr\\share\\fonts\\noto\\NotoSans-Regular.ttf",
        "Z:\\usr\\share\\fonts\\Adwaita\\AdwaitaSans-Regular.ttf"
    };
    ui = add_first_available_font(io, linux_fonts, 5, 16.0f, "zm_ui");
    if (ui != nullptr) {
        g_fonts.ui = ui;
        g_fonts.small = ui;
        g_fonts.title = ui;
        return;
    }

    /* 5. Windows fonts in the prefix. */
    wchar_t windir[MAX_PATH];
    if (GetWindowsDirectoryW(windir, MAX_PATH) > 0) {
        const wchar_t *names[] = { L"Fonts\\segoeui.ttf", L"Fonts\\tahoma.ttf",
                                   L"Fonts\\arial.ttf", L"Fonts\\verdana.ttf" };
        for (const wchar_t *name : names) {
            std::wstring full = std::wstring(windir) + L"\\" + name;
            if (GetFileAttributesW(full.c_str()) == INVALID_FILE_ATTRIBUTES) {
                continue;
            }
            std::string narrow = wide_to_utf8(full.c_str());
            const char *narrow_paths[] = { narrow.c_str() };
            ImFont *font = add_first_available_font(io, narrow_paths, 1, 16.0f, "zm_ui");
            if (font != nullptr) {
                g_fonts.title = font;
                g_fonts.ui = font;
                g_fonts.small = font;
                return;
            }
        }
    }

    ImFont *def = io.Fonts->AddFontDefault();
    g_fonts.title = def;
    g_fonts.ui = def;
    g_fonts.small = def;
    ZM_LOG_INFO("Using ImGui default font");
}

bool ensure_initialized(IDirect3DDevice9 *device, HWND override_window, const RECT *src, const RECT *dst,
                        HWND present_window)
{
    (void)src;
    (void)dst;
    (void)present_window;
    if (g_app.imgui_ready) {
        return true;
    }

    HWND hwnd = nullptr;
    if (override_window != nullptr && IsWindow(override_window)) {
        hwnd = override_window;
    }
    if (hwnd == nullptr) {
        D3DDEVICE_CREATION_PARAMETERS cp;
        memset(&cp, 0, sizeof(cp));
        if (SUCCEEDED(device->GetCreationParameters(&cp))) {
            hwnd = cp.hFocusWindow;
        }
    }
    if (hwnd == nullptr || !IsWindow(hwnd)) {
        hwnd = find_game_window();
    }
    if (hwnd == nullptr || !IsWindow(hwnd)) {
        static bool logged_waiting = false;
        if (!logged_waiting) {
            logged_waiting = true;
            ZM_LOG_INFO("Overlay waiting for the Black Ops game window...");
        }
        return false; /* window not created yet; retry on next Present */
    }
    g_app.hwnd = hwnd;
    ZM_LOG_INFO("Overlay using game window hwnd=%p", (void *)hwnd);

    g_app.cfg.path = config_default_path();
    bool cfg_loaded = config_load(g_app.cfg);

    /* The launcher can force console access for direct map starts; without a
     * console we cannot issue the `map <id>` command after the frontend loads. */
    char env_force[16] = {};
    DWORD force_len = GetEnvironmentVariableA("ZOMBIES_MANAGER_FORCE_CONSOLE",
                                              env_force, (DWORD)sizeof(env_force));
    if (force_len > 0 && strcmp(env_force, "1") == 0) {
        g_app.cfg.console_enabled = true;
    }
    char env_map[256] = {};
    DWORD map_len = GetEnvironmentVariableA("ZOMBIES_MANAGER_START_MAP",
                                           env_map, (DWORD)sizeof(env_map));
    if (map_len > 0 && map_len < sizeof(env_map)) {
        g_app.auto_map = env_map;
        g_app.auto_done = false;
        g_app.auto_stage = 0;
        g_app.auto_since = 0;
    }
    char env_blank[8] = {};
    DWORD blank_len = GetEnvironmentVariableA("ZOMBIES_MANAGER_DIAG_BLANK_LOBBY", env_blank,
                                              (DWORD)sizeof(env_blank));
    if (blank_len > 0 && strcmp(env_blank, "1") == 0) {
        g_app.diag_blank_lobby = true;
        ZM_LOG_INFO("Diagnostic: lobby drawing disabled; stock frontend suppression stays on");
    }
    char env_nolobby[8] = {};
    DWORD nolobby_len = GetEnvironmentVariableA("ZOMBIES_MANAGER_NO_LOBBY", env_nolobby,
                                                (DWORD)sizeof(env_nolobby));
    if (nolobby_len > 0 && strcmp(env_nolobby, "1") == 0) {
        g_app.no_lobby = true;
        ZM_LOG_INFO("Native frontend mode: ImGui lobby disabled (stock frontend drives menus)");
    }
    ZM_LOG_INFO("Config path: %s (loaded=%d) hwnd=%p auto_map='%s'",
                g_app.cfg.path.c_str(), cfg_loaded ? 1 : 0, (void *)hwnd,
                g_app.auto_map.c_str());

    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr; /* do not write imgui.ini into the game directory */
    io.LogFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    load_fonts();

    if (!ImGui_ImplWin32_Init(hwnd)) {
        ZM_LOG_ERROR("ImGui_ImplWin32_Init failed");
        return false;
    }
    if (!ImGui_ImplDX9_Init(device)) {
        ZM_LOG_ERROR("ImGui_ImplDX9_Init failed");
        ImGui_ImplWin32_Shutdown();
        return false;
    }

    g_app.hotkeys.init(&g_app.cfg);
    g_app.bridge.init(&g_app.cfg, hwnd);
    g_app.world.resolve();
    g_app.aimbot.init();
    g_app.cheats = std::make_unique<Cheats>(&g_app.bridge);
    g_app.menu = std::make_unique<ModMenu>(*g_app.cheats, g_app.hotkeys, g_app.cfg,
                                           g_app.bridge, &g_app.aimbot);
    if (g_app.auto_map.empty() && !g_app.no_lobby) {
        /* Normal start: the mod's own BLACK OPS ZOMBIES lobby replaces the
         * stock frontend; no launcher-side map automation is involved. */
        g_app.lobby = std::make_unique<LobbyMenu>();
        ZM_LOG_INFO("In-game lobby enabled: BLACK OPS ZOMBIES front end");
    }
    /* Data-driven game modes (built-ins + <config dir>/modes/<id>/mode.ini). */
    game_modes::init(g_app.cfg.path);
    mod_menu_apply_style(g_app.cfg);

    SetLastError(0);
    LONG_PTR prev = SetWindowLongPtrW(hwnd, GWLP_WNDPROC, (LONG_PTR)&overlay_wndproc);
    if (prev == 0 && GetLastError() != 0) {
        ZM_LOG_WARN("SetWindowLongPtrW(GWLP_WNDPROC) failed: %lu", (unsigned long)GetLastError());
    } else {
        g_app.old_wndproc = reinterpret_cast<WNDPROC>(prev);
        ZM_LOG_INFO("Subclassed game window WndProc (old=%p)", (void *)g_app.old_wndproc);
    }

    g_app.imgui_ready = true;
    const char *toggle_key = g_app.hotkeys.binding(ZM_ACTION_TOGGLE_MENU).empty()
                                 ? "+"
                                 : g_app.hotkeys.binding(ZM_ACTION_TOGGLE_MENU).c_str();
    ZM_LOG_INFO("Overlay ready: ImGui %s; press '%s' to open the mod menu",
                IMGUI_VERSION, toggle_key);
    return true;
}

/* ------------------------------------------------------------------------- */
/* Auto map launch (drives the game menu through the console bridge)         */
/* ------------------------------------------------------------------------- */

void auto_start_tick()
{
    if (g_app.auto_map.empty() || g_app.auto_done) {
        return;
    }
    DWORD now = GetTickCount();
    switch (g_app.auto_stage) {
    case 0:
        g_app.auto_stage = 1;
        g_app.auto_since = now;
        ZM_LOG_INFO("Auto map '%s': waiting for the frontend to appear...",
                    g_app.auto_map.c_str());
        break;
    case 1:
        if (now - g_app.auto_since >= 7000) {
            /* Dismiss the "Press Any Key" intro screen. */
            g_app.bridge.send_key_tap(VK_SPACE);
            g_app.auto_stage = 2;
            g_app.auto_since = now;
            ZM_LOG_INFO("Auto map: pressed Space to dismiss the intro screen");
        }
        break;
    case 2:
        if (now - g_app.auto_since >= 2500) {
            /* Cbuf_AddText executes on the next engine frame without needing
             * synthetic typing or console UI focus. */
            ActionResult r = g_app.bridge.execute_console("map " + g_app.auto_map);
            ZM_LOG_INFO("Auto map: console command %s (%s)",
                        r.ok ? "submitted" : "failed", r.message.c_str());
            g_app.auto_stage = 3;
            g_app.auto_since = now;
        }
        break;
    case 3:
        if (now - g_app.auto_since >= 2000) {
            g_app.auto_stage = 4;
            g_app.auto_done = true;
            ZM_LOG_INFO("Auto map request finished for '%s'", g_app.auto_map.c_str());
        }
        break;
    default:
        break;
    }
}

/* ------------------------------------------------------------------------- */
/* Hotkey callback                                                           */
/* ------------------------------------------------------------------------- */

/* Count zombies whose projected box intersects the screen; optionally return
 * the first on-screen zombie index (for the status line / diagnostics). */
int zombies_on_screen(const WorldState &ws, int *first_index)
{
    if (first_index != nullptr) {
        *first_index = -1;
    }
    if (!ws.valid) {
        return 0;
    }
    const float sw = (float)ws.screen_w;
    const float sh = (float)ws.screen_h;
    int count = 0;
    for (const ZombieInfo &z : ws.zombies) {
        float fx = 0.0f, fy = 0.0f, hx = 0.0f, hy = 0.0f;
        if (!project_to_screen(ws, z.feet, fx, fy) ||
            !project_to_screen(ws, z.head, hx, hy)) {
            continue;
        }
        const float left = fx < hx ? fx : hx;
        const float right = fx > hx ? fx : hx;
        const float top = fy < hy ? fy : hy;
        const float bottom = fy > hy ? fy : hy;
        if (right < 0.0f || left > sw || bottom < 0.0f || top > sh) {
            continue;
        }
        if (count == 0 && first_index != nullptr) {
            *first_index = z.index;
        }
        count++;
    }
    return count;
}

void log_world_snapshot_impl()
{
    const WorldState &ws = g_app.world.state();
    ZM_LOG_INFO("DRAWWORLD eye=%.1f,%.1f,%.1f yaw=%.2f pitch=%.2f valid=%d zombies=%d",
                ws.eye.x, ws.eye.y, ws.eye.z, ws.view_yaw, ws.view_pitch, ws.valid ? 1 : 0,
                (int)ws.zombies.size());
    for (const ZombieInfo &z : ws.zombies) {
        ZM_LOG_INFO("DRAWZOMBIE idx=%d feet=%.1f,%.1f,%.1f head=%.1f,%.1f,%.1f hp=%d dist=%.1f",
                    z.index, z.feet.x, z.feet.y, z.feet.z, z.head.x, z.head.y, z.head.z,
                    z.health, z.distance);
    }
}

std::string diag_state_path(const std::string &bmp_path)
{
    std::string p = bmp_path;
    if (p.size() >= 4 && p.compare(p.size() - 4, 4, ".bmp") == 0) {
        p.erase(p.size() - 4);
    }
    p += "_state.txt";
    return p;
}

/*
 * Companion state dump next to every screenshot. This is what makes visual
 * debugging reliable: the image and the numeric ground truth (config, dvar
 * read-backs, chams learning, world/zombie snapshot, aimbot status) come from
 * the same frame.
 */
void write_diag_state(const std::string &bmp_path)
{
    const std::string path = diag_state_path(bmp_path);
    FILE *f = fopen(path.c_str(), "w");
    if (f == nullptr) {
        ZM_LOG_WARN("Diag state could not be written: %s", path.c_str());
        return;
    }
    SYSTEMTIME st;
    GetLocalTime(&st);
    const WorldState &ws = g_app.world.state();
    int first_on_screen = -1;
    const int on_screen = zombies_on_screen(ws, &first_on_screen);

    fprintf(f, "version=%s\n", ZM_VERSION);
    fprintf(f, "time=%04d-%02d-%02d %02d:%02d:%02d.%03d\n", st.wYear, st.wMonth,
            st.wDay, st.wHour, st.wMinute, st.wSecond, (int)st.wMilliseconds);
    fprintf(f, "screenshot=%s\n", bmp_path.c_str());
    fprintf(f, "menu=%s\n", g_app.show_menu ? "open" : "closed");
    fprintf(f, "config: chams=%d color=%d through_walls=%d | esp=%d boxes=%d names=%d "
               "health=%d bars=%d | aimbot=%d ads_only=%d triggerbot=%d | "
               "shoot_through_walls=%d | camera_fov=%.0f tp=%d range=%.0f | "
               "speed=%.2f super_jump=%d jump_mult=%.2f | zombie_hp_mult=%.2f "
               "zombie_dmg_mult=%.2f\n",
            g_app.cfg.chams_enabled ? 1 : 0, g_app.cfg.chams_color,
            g_app.cfg.chams_through_walls ? 1 : 0, g_app.cfg.esp_enabled ? 1 : 0,
            g_app.cfg.esp_boxes ? 1 : 0, g_app.cfg.esp_names ? 1 : 0,
            g_app.cfg.esp_health ? 1 : 0, g_app.cfg.esp_health_bars ? 1 : 0,
            g_app.cfg.aimbot_enabled ? 1 : 0, g_app.cfg.aimbot_ads_only ? 1 : 0,
            g_app.cfg.triggerbot_enabled ? 1 : 0,
            g_app.cfg.shoot_through_walls ? 1 : 0, g_app.cfg.camera_fov,
            g_app.cfg.camera_third_person ? 1 : 0, g_app.cfg.camera_third_person_range,
            g_app.cfg.player_speed_mult, g_app.cfg.player_super_jump ? 1 : 0,
            g_app.cfg.player_jump_mult, g_app.cfg.zombie_health_multiplier,
            g_app.cfg.zombie_damage_multiplier);
    fprintf(f, "chams: enabled=%d learned=%d tex=", chams::enabled() ? 1 : 0,
            chams::learned_count());
    for (int i = 0; i < chams::learned_count(); ++i) {
        fprintf(f, "%s%p", i == 0 ? "" : ",", chams::learned_texture(i));
    }
    fprintf(f, "\n");
    {
        char cand[640];
        chams::describe_candidates(cand, sizeof(cand));
        fprintf(f, "chams_candidates: gameplay=%d %s\n", chams::gameplay() ? 1 : 0, cand);
    }
    const std::string dvars = g_app.bridge.tunables().live_values();
    fprintf(f, "dvars: %s\n", dvars.c_str());
    if (g_app.cheats) {
        fprintf(f, "aimbot: %s\n", g_app.aimbot.status_text());
    }
    {
        XINPUT_STATE xs;
        memset(&xs, 0, sizeof(xs));
        const DWORD xi_res = XInputGetState(0, &xs);
        HWND fg = GetForegroundWindow();
        DWORD fg_pid = 0;
        if (fg != nullptr) {
            GetWindowThreadProcessId(fg, &fg_pid);
        }
        fprintf(f, "input: rmb_msg=%d v_msg=%d rmb_async=%d v_async=%d "
                   "xinput=%d lt=%d foreground=%s\n",
                g_app.rmb_down ? 1 : 0, g_app.v_down ? 1 : 0,
                (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0 ? 1 : 0,
                (GetAsyncKeyState('V') & 0x8000) != 0 ? 1 : 0,
                xi_res == ERROR_SUCCESS ? 1 : 0,
                xi_res == ERROR_SUCCESS ? (int)xs.Gamepad.bLeftTrigger : -1,
                fg_pid == GetCurrentProcessId() ? "game" : "other");
    }
    fprintf(f, "world: valid=%d screen=%dx%d view_yaw=%.1f view_pitch=%.1f fov_x=%.3f "
               "fov_y=%.3f eye=%.1f,%.1f,%.1f zombies=%d on_screen=%d\n",
            ws.valid ? 1 : 0, ws.screen_w, ws.screen_h, ws.view_yaw, ws.view_pitch,
            ws.fov_x, ws.fov_y, ws.eye.x, ws.eye.y, ws.eye.z,
            (int)ws.zombies.size(), on_screen);
    const float sw = (float)ws.screen_w;
    const float sh = (float)ws.screen_h;
    for (const ZombieInfo &z : ws.zombies) {
        float fx = 0.0f, fy = 0.0f, hx = 0.0f, hy = 0.0f;
        bool on = false;
        if (ws.valid && project_to_screen(ws, z.feet, fx, fy) &&
            project_to_screen(ws, z.head, hx, hy)) {
            const float left = fx < hx ? fx : hx;
            const float right = fx > hx ? fx : hx;
            const float top = fy < hy ? fy : hy;
            const float bottom = fy > hy ? fy : hy;
            on = !(right < 0.0f || left > sw || bottom < 0.0f || top > sh);
            fprintf(f, "zombie idx=%d hp=%d/%d dist=%.0f pos=%.1f,%.1f,%.1f "
                       "screen=%.0f,%.0f,%.0f,%.0f on_screen=%d\n",
                    z.index, z.health, z.max_health, z.distance, z.feet.x, z.feet.y,
                    z.feet.z, left, top, right, bottom, on ? 1 : 0);
        } else {
            fprintf(f, "zombie idx=%d hp=%d/%d dist=%.0f pos=%.1f,%.1f,%.1f "
                       "screen=off on_screen=0\n",
                    z.index, z.health, z.max_health, z.distance, z.feet.x, z.feet.y,
                    z.feet.z);
        }
    }
    fprintf(f, "trace (newest first: dt_ms yaw pitch rmb_msg aim_active target fg zombies):\n");
    {
        const int n = g_app.trace_pos < AppState::kTraceLen ? g_app.trace_pos : AppState::kTraceLen;
        const DWORD newest = g_app.trace_pos > 0
                                 ? g_app.trace[(g_app.trace_pos - 1) % AppState::kTraceLen].ms
                                 : 0;
        for (int k = 0; k < n && k < 60; ++k) {
            int idx = g_app.trace_pos - 1 - k;
            idx %= AppState::kTraceLen;
            if (idx < 0) {
                idx += AppState::kTraceLen;
            }
            const AppState::FrameTrace &t = g_app.trace[idx];
            fprintf(f, "trace %ld yaw=%.1f pitch=%.1f rmb=%d aim=%d target=%d fg=%d z=%d\n",
                    (long)(newest - t.ms), t.yaw, t.pitch, (int)t.rmb, (int)t.aim,
                    (int)t.target, (int)t.fg, (int)t.zombies);
        }
    }
    fclose(f);
    ZM_LOG_INFO("Diag state saved: %s", path.c_str());
}

void on_hotkey(ZmActionId id)
{
    if (id == ZM_ACTION_TOGGLE_MENU) {
        g_app.show_menu = !g_app.show_menu;
        ZM_LOG_INFO("Mod menu %s", g_app.show_menu ? "opened" : "closed");
        return;
    }
    if (id == ZM_ACTION_SCREENSHOT) {
        g_app.screenshot_requested = true;
        return;
    }
    if (g_app.show_menu && ImGui::GetCurrentContext() != nullptr &&
        ImGui::GetIO().WantTextInput) {
        /* Do not fire gameplay hotkeys while the user is typing in a menu field. */
        return;
    }
    if (!g_app.cheats) {
        return;
    }
    ActionResult result = g_app.cheats->execute_hotkey(id);
    if (g_app.menu) {
        g_app.menu->notify(result.message, !result.ok);
    }
}

/*
 * Save the current back buffer (game + overlay) as an uncompressed 32-bit BMP
 * into <log dir>/../screenshots/. Driven by the Screenshot hotkey
 * (PrintScreen by default) and executed on the render thread inside Present,
 * so it captures exactly what is about to be presented.
 */
bool save_backbuffer_screenshot(IDirect3DDevice9 *device, std::string *out_path)
{
    if (device == nullptr) {
        return false;
    }
    IDirect3DSurface9 *rt = nullptr;
    if (FAILED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &rt)) || rt == nullptr) {
        ZM_LOG_WARN("Screenshot: GetBackBuffer failed");
        return false;
    }
    D3DSURFACE_DESC sd;
    if (FAILED(rt->GetDesc(&sd))) {
        rt->Release();
        return false;
    }
    if (sd.Format != D3DFMT_A8R8G8B8 && sd.Format != D3DFMT_X8R8G8B8) {
        ZM_LOG_WARN("Screenshot: unsupported back buffer format %d", (int)sd.Format);
        rt->Release();
        return false;
    }
    IDirect3DSurface9 *sys = nullptr;
    if (FAILED(device->CreateOffscreenPlainSurface(sd.Width, sd.Height, sd.Format,
                                                    D3DPOOL_SYSTEMMEM, &sys, nullptr)) ||
        sys == nullptr) {
        ZM_LOG_WARN("Screenshot: CreateOffscreenPlainSurface failed");
        rt->Release();
        return false;
    }
    bool ok = false;
    if (SUCCEEDED(device->GetRenderTargetData(rt, sys))) {
        D3DLOCKED_RECT lr;
        if (SUCCEEDED(sys->LockRect(&lr, nullptr, D3DLOCK_READONLY))) {
            std::string log_path = zm_log::path();
            size_t slash = log_path.find_last_of("\\/");
            std::string log_dir = slash == std::string::npos ? std::string(".")
                                                             : log_path.substr(0, slash);
            std::string shot_dir = log_dir + "\\..\\screenshots";
            CreateDirectoryA(shot_dir.c_str(), nullptr);
            SYSTEMTIME st;
            GetLocalTime(&st);
            char name[96];
            snprintf(name, sizeof(name), "shot_%04d%02d%02d_%02d%02d%02d_%03d.bmp",
                     st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond,
                     st.wMilliseconds);
            std::string full = shot_dir + "\\" + name;
            FILE *fp = fopen(full.c_str(), "wb");
            if (fp != nullptr) {
                BITMAPFILEHEADER bf;
                memset(&bf, 0, sizeof(bf));
                bf.bfType = 0x4D42;
                bf.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
                bf.bfSize = bf.bfOffBits + (DWORD)(sd.Width * sd.Height * 4);
                BITMAPINFOHEADER bi;
                memset(&bi, 0, sizeof(bi));
                bi.biSize = sizeof(BITMAPINFOHEADER);
                bi.biWidth = (LONG)sd.Width;
                bi.biHeight = (LONG)sd.Height; /* bottom-up rows */
                bi.biPlanes = 1;
                bi.biBitCount = 32;
                bi.biCompression = BI_RGB;
                bi.biSizeImage = sd.Width * sd.Height * 4;
                fwrite(&bf, 1, sizeof(bf), fp);
                fwrite(&bi, 1, sizeof(bi), fp);
                bool write_ok = true;
                for (int y = (int)sd.Height - 1; y >= 0; --y) {
                    const unsigned char *row = static_cast<const unsigned char *>(lr.pBits) +
                                               (size_t)y * (size_t)lr.Pitch;
                    if (fwrite(row, 1, (size_t)sd.Width * 4, fp) != (size_t)sd.Width * 4) {
                        write_ok = false;
                        break;
                    }
                }
                fclose(fp);
                ok = write_ok;
                if (ok && out_path != nullptr) {
                    *out_path = full;
                }
            }
            sys->UnlockRect();
        }
    }
    sys->Release();
    rt->Release();
    return ok;
}

} /* namespace */

const FontSet &fonts()
{
    return g_fonts;
}

void log_world_for_drawlog()
{
    log_world_snapshot_impl();
}

void debug_counts(int *alive, int *on_screen)
{
    const WorldState &ws = g_app.world.state();
    if (alive != nullptr) {
        *alive = (int)ws.zombies.size();
    }
    if (on_screen != nullptr) {
        *on_screen = ws.valid ? zombies_on_screen(ws, nullptr) : 0;
    }
}

void on_present(IDirect3DDevice9 *device, const RECT *src, const RECT *dst,
                HWND override_window, const RGNDATA *dirty)
{
    (void)dirty;
    if (device == nullptr) {
        return;
    }
    if (!ensure_initialized(device, override_window, src, dst, nullptr)) {
        return;
    }

    if (g_app.bridge.window() != g_app.hwnd) {
        g_app.bridge.set_window(g_app.hwnd);
    }

    /* Hotkeys are dispatched from overlay_wndproc() on key-down messages;
     * this is reliable under Wine even for very short synthetic taps. */
    auto_start_tick();

    /* In-game lobby state machine (only when the game was NOT started
     * straight into a map by the launcher). Drives the BLACK OPS ZOMBIES
     * front end: boot -> lobby -> loading -> in-match -> lobby.
     * The engine's "mapname" dvar tells frontend ("frontend") from a running
     * map (map id such as "zombie_theater"). */
    std::string cur_mapname;
    bool cur_mapname_ok = false;
    if (g_app.lobby != nullptr) {
        cur_mapname_ok = read_mapname(cur_mapname);
        static std::string last_mapname = "?";
        if (cur_mapname_ok && cur_mapname != last_mapname) {
            last_mapname = cur_mapname;
            ZM_LOG_INFO("Map state: mapname='%s'", cur_mapname.c_str());
        }
        bool in_game = false;
        if (cur_mapname_ok) {
            in_game = !cur_mapname.empty() && cur_mapname != "frontend";
        } else {
            /* Fallback if the dvar could not be resolved: cl_ingame boolean. */
            uintptr_t dv = 0;
            int v = 0;
            if (mem::read((uintptr_t)0x2910158, dv) && dv > 0x10000u &&
                mem::read(dv + 0x18, v)) {
                in_game = v != 0;
            }
        }
        g_app.lobby->update(g_app.bridge, in_game);
    }
    const bool lobby_on = lobby_ui_active();
    const bool ui_block = g_app.show_menu || lobby_on;
    /* Stock frontend suppression: while the BLACK OPS ZOMBIES lobby is up it
     * replaces the stock frontend completely. The engine renders its frontend
     * scene and stock menu into the back buffer before Present is reached, so
     * wipe the buffer before drawing our lobby. No stock menu pixels survive
     * and the lobby is the only UI on screen. */
    if (lobby_on) {
        device->Clear(0, nullptr, D3DCLEAR_TARGET, D3DCOLOR_XRGB(8, 6, 5), 1.0f, 0);
        if (!g_app.frontend_cleared_logged) {
            g_app.frontend_cleared_logged = true;
            ZM_LOG_INFO("Frontend suppressed: clearing the stock frontend frame under the lobby");
        }
    } else {
        g_app.frontend_cleared_logged = false;
    }
    /* Active game mode: the lobby selection, or Standard for launcher-driven
     * map starts (where the lobby is not used). */
    const GameModeInfo &gm = g_app.lobby != nullptr ? game_modes::at(g_app.lobby->mode())
                                                    : game_modes::at(0);
    const bool gm_standard = (gm.id == "standard");

    /* Fullbright is applied through the console bridge whenever the config
     * value changes. No-fog, camera FOV / third person, fall damage, sprint,
     * melee range/width, recoil and weapon sway are written directly to their
     * resolved dvars in the per-frame tunables block below; the super jump
     * impulse is applied to the playerState velocity in the same block. */
    {
        static int last_fullbright = -1;
        if (g_app.bridge.console_available()) {
            const int fb = g_app.cfg.esp_fullbright ? 1 : 0;
            if (fb != last_fullbright) {
                ActionResult r = g_app.bridge.execute_console(fb ? "r_fullbright 1" : "r_fullbright 0");
                if (r.ok) {
                    last_fullbright = fb;
                    ZM_LOG_INFO("Fullbright %s", fb ? "ON" : "OFF");
                }
            }
        }
    }

    /* ADS + knife gesture toggles the modded-lobby overlay (gameplay only;
     * the in-game zombies lobby owns input in the frontend). */
    if (g_app.imgui_ready && !g_app.hotkeys.capturing() && !lobby_on) {
        bool gesture = detect_toggle_gesture();
        if (gesture && !g_app.prev_toggle_gesture) {
            g_app.show_menu = !g_app.show_menu;
            ZM_LOG_INFO("ADS + Knife gesture: mod lobby %s",
                        g_app.show_menu ? "opened" : "closed");
        }
        g_app.prev_toggle_gesture = gesture;
    }

    /* Chams state is consumed by the D3D9 DrawIndexedPrimitive hook. Learning
     * only runs during live gameplay with zombies present and no menu open,
     * so frontend / loading / pause screens cannot teach it prop textures. */
    chams::configure(g_app.cfg.chams_enabled, g_app.cfg.chams_color,
                     g_app.cfg.chams_through_walls);
    {
        const WorldState &ws_chams = g_app.world.state();
        chams::set_gameplay(ws_chams.valid && !ws_chams.zombies.empty() && !ui_block);
    }

    /* Refresh the live camera/entity snapshot and run aim assist every frame,
     * even while the lobby is closed. The aimbot only writes the shared aim
     * override while active; it is cleared while a menu is open. */
    g_app.world.update();
    g_app.aimbot.update(g_app.world.state(), g_app.cfg, ui_block, g_app.rmb_down);

    /* Per-frame input/camera trace for diagnostics (also useful when the user
     * reports flicker between snapshots). */
    {
        const WorldState &ws_t = g_app.world.state();
        HWND fg_t = GetForegroundWindow();
        DWORD fg_pid_t = 0;
        if (fg_t != nullptr) {
            GetWindowThreadProcessId(fg_t, &fg_pid_t);
        }
        AppState::FrameTrace &t = g_app.trace[g_app.trace_pos % AppState::kTraceLen];
        g_app.trace_pos++;
        t.ms = GetTickCount();
        t.yaw = ws_t.view_yaw;
        t.pitch = ws_t.view_pitch;
        t.rmb = g_app.rmb_down ? 1 : 0;
        t.aim = g_app.aimbot.active() ? 1 : 0;
        t.target = (unsigned char)(g_app.aimbot.target_index() & 0xFF);
        t.fg = (fg_pid_t == GetCurrentProcessId()) ? 1 : 0;
        t.zombies = (unsigned char)(ws_t.zombies.size() > 255 ? 255 : ws_t.zombies.size());
    }

    /* Keep the ammo override in sync with the Weapons menu / config, pin
     * frozen zombies every frame while Freeze Zombies is enabled, and apply
     * the zombie health / player damage multipliers. The health multiplier
     * runs before the Next Round state machine so newly spawned next-round
     * zombies are already scaled when their base health is compared. */
    g_app.bridge.set_ammo_override(g_app.cfg.unlimited_ammo, g_app.cfg.magazine_size);
    g_app.bridge.set_speed_multiplier(g_app.cfg.player_speed_mult);
    DvarTunableState tunables;
    tunables.no_fall_damage = g_app.cfg.player_no_fall_damage;
    tunables.infinite_sprint = g_app.cfg.player_infinite_sprint;
    tunables.melee_mult = g_app.cfg.player_melee_mult;
    tunables.melee_width_mult = g_app.cfg.player_melee_width_mult;
    tunables.no_recoil = g_app.cfg.player_no_recoil;
    tunables.no_sway = g_app.cfg.player_no_sway;
    tunables.no_fog = g_app.cfg.esp_nofog;
    tunables.sprint_speed_scale = g_app.cfg.player_sprint_speed_scale;
    tunables.back_speed_scale = g_app.cfg.player_back_speed_scale;
    tunables.strafe_speed_scale = g_app.cfg.player_strafe_speed_scale;
    tunables.fov = g_app.cfg.camera_fov;
    tunables.third_person = g_app.cfg.camera_third_person;
    tunables.third_person_range = g_app.cfg.camera_third_person_range;
    /* Optional engine penetration dvar bump (returns to base values when the
     * setting is off). The actual wall penetration is applied by the
     * Shoot Through Walls bridge in Cheats::tick_shoot_through_walls. */
    tunables.shoot_through_walls = g_app.cfg.shoot_through_walls;
    g_app.bridge.apply_dvar_tunables(tunables);
    g_app.bridge.jump_boost().apply(g_app.cfg.player_super_jump ? g_app.cfg.player_jump_mult
                                                                : 1.0);
    double damage_mult = g_app.cfg.zombie_damage_multiplier * gm.player_damage_mult;
    if (damage_mult > 100000.0) {
        damage_mult = 100000.0;
    }
    if (g_app.cheats && g_app.cheats->instakill_active() && damage_mult < 100.0) {
        damage_mult = 100.0; /* Insta-Kill power-up window */
    }
    g_app.bridge.set_damage_multiplier(damage_mult);
    g_app.bridge.apply_zombie_health_multiplier(g_app.cfg.zombie_health_multiplier *
                                                gm.zombie_health_mult);
    if (g_app.cheats && g_app.cheats->freeze_zombies_on) {
        g_app.bridge.apply_zombie_freeze();
    }
    if (g_app.cheats) {
        g_app.cheats->tick_finish_round();
        g_app.cheats->tick_triggerbot(g_app.world.state(), g_app.cfg, ui_block);
        g_app.cheats->tick_shoot_through_walls(g_app.world.state(), g_app.cfg, ui_block);
    }

    /* ---------------- Game mode runtime (game_modes.cpp) ---------------- */
    {
        const DWORD now_ms = GetTickCount();
        const uint32_t kill_seq = g_zm_kill_seq;
        if (!g_app.gm_kill_init) {
            g_app.gm_kill_init = true;
            g_app.gm_last_kill_seq = kill_seq;
        }
        const uint32_t new_kills = kill_seq - g_app.gm_last_kill_seq;
        g_app.gm_last_kill_seq = kill_seq;

        int php = 0;
        int pmax = 0;
        const bool have_hp = g_app.bridge.player_health(php, pmax);
        const bool mode_active = g_app.lobby != nullptr && g_app.world.state().valid &&
                                 !ui_block && (!have_hp || php > 0);
        if (mode_active && cur_mapname_ok && g_app.gm_map != cur_mapname) {
            g_app.gm_map = cur_mapname;
            g_app.gm_kills = 0;
            g_app.gm_reward_index = 0;
            g_app.gm_hunger_ms = 0;
            g_app.gm_weapon.clear();
            ZM_LOG_INFO("Game mode: '%s' (%s) active on map '%s'", gm.name.c_str(), gm.id.c_str(),
                        cur_mapname.c_str());
        }
        if (mode_active) {
            uint32_t kills_left = new_kills;
            while (kills_left > 0) {
                kills_left--;
                g_app.gm_kills++;
                if (gm.kill_heal > 0) {
                    g_app.bridge.heal_player(gm.kill_heal);
                }
                if (!gm.kill_reward_list.empty() && gm.kill_reward != "none") {
                    size_t idx = 0;
                    const size_t n = gm.kill_reward_list.size();
                    if (gm.kill_reward == "next_weapon") {
                        idx = (size_t)(g_app.gm_reward_index % (int)n);
                        g_app.gm_reward_index++;
                    } else {
                        /* random_weapon: deterministic mix of kill count + time */
                        idx = (size_t)(((uint32_t)g_app.gm_kills * 2654435761u + now_ms) % (uint32_t)n);
                    }
                    const std::string &wid = gm.kill_reward_list[idx];
                    ActionResult r = g_app.bridge.execute_console("give " + wid);
                    if (r.ok) {
                        g_app.gm_weapon = wid;
                        ZM_LOG_INFO("Game mode '%s': kill #%d -> give %s", gm.id.c_str(),
                                    g_app.gm_kills, wid.c_str());
                    }
                }
            }
            if (gm.hunger_interval_ms > 0 && gm.hunger_damage > 0) {
                if (g_app.gm_hunger_ms == 0) {
                    g_app.gm_hunger_ms = now_ms;
                } else if (now_ms - g_app.gm_hunger_ms >= (DWORD)gm.hunger_interval_ms) {
                    g_app.gm_hunger_ms = now_ms;
                    g_app.bridge.damage_player(gm.hunger_damage);
                    int hp = 0;
                    int mhp = 0;
                    g_app.bridge.player_health(hp, mhp);
                    ZM_LOG_INFO("Game mode '%s': hunger -%d hp (player %d/%d)", gm.id.c_str(),
                                gm.hunger_damage, hp, mhp);
                }
            }
        }
    }

    static bool logged_first_frame = false;
    if (g_app.show_menu && !lobby_on) {
        if (!g_app.menu_pause_sent) {
            /* Pause the single-player simulation while the overlay is open so
             * the cursor/controller can be used freely and zombies do not
             * attack during menu navigation. "pause" is the same command bound
             * to the game's PAUSE key and toggles the solo pause state. */
            if (g_app.menu) {
                g_app.menu->on_menu_opened();
            }
            ActionResult r = g_app.bridge.execute_console("pause", false);
            ZM_LOG_INFO("Menu opened: pause command %s", r.ok ? "submitted" : "failed");
            g_app.menu_pause_sent = r.ok;
        }
    } else if (!lobby_on && g_app.menu_pause_sent) {
        /* Toggle pause again to resume the match when the menu closes. */
        ActionResult r = g_app.bridge.execute_console("pause", false);
        ZM_LOG_INFO("Menu closed: resume command %s", r.ok ? "submitted" : "failed");
        g_app.menu_pause_sent = false;
    }
    update_cursor(ui_block);
    if (g_app.imgui_ready) {
        /* Software cursor for menus. Fullscreen Black Ops owns/hides the OS
         * cursor and under Wine ShowCursor/SetCursor alone does not reliably
         * bring it back, so while the lobby or the cheat menu is interactive
         * ImGui draws its own arrow at io.MousePos inside the frame. */
        ImGui::GetIO().MouseDrawCursor = ui_block;
    }

    /* ESP/HUD visuals, the FOV ring, custom crosshair, radar and perk badges
     * need ImGui frames even with the mod menu closed (no input is routed to
     * ImGui or captured from the game while show_menu is false). */
    const WorldState &world_state = g_app.world.state();
    const bool esp_visible = !ui_block && world_state.valid &&
                             (g_app.cfg.esp_enabled || g_app.cfg.esp_crosshair ||
                              g_app.cfg.esp_radar ||
                              (g_app.cfg.aimbot_enabled && g_app.cfg.esp_fov_circle));
    bool badges_visible = false;
    if (!ui_block && g_app.bridge.perks_available()) {
        for (int i = 0; i < 8; ++i) {
            if (g_app.bridge.has_perk(i)) {
                badges_visible = true;
                break;
            }
        }
    }
    const bool guide_on = guide_panel_active();
    const bool mode_hud = !ui_block && g_app.lobby != nullptr && !gm_standard && world_state.valid;
    if (lobby_on || g_app.show_menu || esp_visible || badges_visible || guide_on || mode_hud) {
        ImGui_ImplDX9_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        if (mode_hud) {
            draw_mode_hud(gm);
        }
        bool lobby_open_mod_menu = false;
        bool lobby_quit = false;
        if (lobby_on && g_app.lobby && !g_app.diag_blank_lobby) {
            g_app.lobby->draw(g_app.bridge, g_app.cfg, g_app.show_menu, lobby_open_mod_menu,
                              lobby_quit);
        }
        if (esp_visible) {
            g_app.esp.draw(world_state, g_app.cfg);
        }
        if (guide_on) {
            draw_guide_panel();
        }
        if (badges_visible) {
            draw_perk_badges();
        }
        if (g_app.show_menu && g_app.menu) {
            g_app.menu->draw(g_app.show_menu);
        }
        /* Render() finalises the frame and populates GetDrawData(). Calling
         * EndFrame() alone would leave GetDrawData() null. */
        ImGui::Render();
        ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
        if (!logged_first_frame && (g_app.show_menu || lobby_on)) {
            logged_first_frame = true;
            ZM_LOG_INFO("First overlay frame rendered successfully");
        }
        if (lobby_open_mod_menu) {
            g_app.show_menu = true;
            if (g_app.menu) {
                g_app.menu->on_menu_opened();
            }
            ZM_LOG_INFO("Lobby: cheat menu opened");
        }
        if (lobby_quit) {
            ZM_LOG_INFO("Lobby: quit requested");
            PostQuitMessage(0);
        }
    }
    /* Auto-capture mode (guide_autoshot_ms > 0): save a screenshot + state
     * bundle every N ms while a live world snapshot exists (capped per run). */
    if (g_app.cfg.guide_autoshot_ms >= 250 && g_app.world.state().valid &&
        !g_app.screenshot_requested && g_app.autoshot_count < 60) {
        const DWORD now_ms = GetTickCount();
        if (now_ms - g_app.autoshot_last_ms >= (DWORD)g_app.cfg.guide_autoshot_ms) {
            g_app.autoshot_last_ms = now_ms;
            g_app.autoshot_count++;
            g_app.screenshot_requested = true;
        }
    }
    if (g_app.screenshot_requested) {
        g_app.screenshot_requested = false;
        std::string shot_path;
        if (save_backbuffer_screenshot(device, &shot_path)) {
            ZM_LOG_INFO("Screenshot saved: %s", shot_path.c_str());
            write_diag_state(shot_path);
        } else {
            ZM_LOG_WARN("Screenshot failed");
        }
    }
}

void on_reset_before(IDirect3DDevice9 *device)
{
    (void)device;
    if (g_app.imgui_ready) {
        ImGui_ImplDX9_InvalidateDeviceObjects();
    }
}

void on_reset_after(IDirect3DDevice9 *device, HRESULT result)
{
    (void)device;
    if (g_app.imgui_ready && SUCCEEDED(result)) {
        ImGui_ImplDX9_CreateDeviceObjects();
    }
}

} /* namespace overlay */
