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
#include "cheats.hpp"
#include "config.hpp"
#include "esp.hpp"
#include "font_resources.h"
#include "game_bridge.hpp"
#include "hotkeys.hpp"
#include "log.hpp"
#include "mod_menu.hpp"
#include "overlay_fonts.hpp"
#include "world.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <memory>
#include <string>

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
    bool cursor_released = false;
    bool menu_pause_sent = false;
    bool prev_toggle_gesture = false;

    ZMConfig cfg;
    HotkeyManager hotkeys;
    GameBridge bridge;
    GameWorld world;
    Aimbot aimbot;
    Esp esp;
    std::unique_ptr<Cheats> cheats;
    std::unique_ptr<ModMenu> menu;

    /* Auto-map state (ZOMBIES_MANAGER_START_MAP from the launcher). */
    std::string auto_map;
    bool auto_done = false;
    int auto_stage = 0;
    DWORD auto_since = 0;
};

AppState g_app;
FontSet g_fonts;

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
 * EnCoRe-style toggle gesture: aim down sights and press the knife/melee
 * button. On an Xbox controller that is hold LT + click R3 (right stick) —
 * the BO1 default bindings (BUTTON_RSTICK "+melee"). On keyboard/mouse it is
 * hold right mouse button + V (MOUSE2 "+toggleads_throw", V "+melee").
 */
bool detect_toggle_gesture()
{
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
    if ((GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0 &&
        (GetAsyncKeyState('V') & 0x8000) != 0) {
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
    /* Hotkey capture gets first refusal on all input. */
    if (g_app.hotkeys.capturing()) {
        if (g_app.hotkeys.handle_capture_message(msg, wparam, lparam)) {
            return 0;
        }
    }

    /* Message-based hotkey dispatch: works on key-down regardless of whether
     * GetAsyncKeyState polling catches the tap under Wine. */
    if (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN || msg == WM_XBUTTONDOWN ||
        msg == WM_MBUTTONDOWN || msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN) {
        bool is_repeat = (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN) &&
                         ((lparam & (1 << 30)) != 0);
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
            return 0; /* capture input so the game does not react behind the menu */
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

void on_hotkey(ZmActionId id)
{
    if (id == ZM_ACTION_TOGGLE_MENU) {
        g_app.show_menu = !g_app.show_menu;
        ZM_LOG_INFO("Mod menu %s", g_app.show_menu ? "opened" : "closed");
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

} /* namespace */

const FontSet &fonts()
{
    return g_fonts;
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

    /* ADS + knife gesture toggles the modded-lobby overlay. */
    if (g_app.imgui_ready && !g_app.hotkeys.capturing()) {
        bool gesture = detect_toggle_gesture();
        if (gesture && !g_app.prev_toggle_gesture) {
            g_app.show_menu = !g_app.show_menu;
            ZM_LOG_INFO("ADS + Knife gesture: mod lobby %s",
                        g_app.show_menu ? "opened" : "closed");
        }
        g_app.prev_toggle_gesture = gesture;
    }

    /* Refresh the live camera/entity snapshot and run aim assist every frame,
     * even while the lobby is closed. The aimbot only writes the shared aim
     * override while active; it is cleared while the menu is open. */
    g_app.world.update();
    g_app.aimbot.update(g_app.world.state(), g_app.cfg, g_app.show_menu);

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
    g_app.bridge.apply_dvar_tunables(tunables);
    g_app.bridge.jump_boost().apply(g_app.cfg.player_super_jump ? g_app.cfg.player_jump_mult
                                                                : 1.0);
    double damage_mult = g_app.cfg.zombie_damage_multiplier;
    if (g_app.cheats && g_app.cheats->instakill_active() && damage_mult < 100.0) {
        damage_mult = 100.0; /* Insta-Kill power-up window */
    }
    g_app.bridge.set_damage_multiplier(damage_mult);
    g_app.bridge.apply_zombie_health_multiplier(g_app.cfg.zombie_health_multiplier);
    if (g_app.cheats && g_app.cheats->freeze_zombies_on) {
        g_app.bridge.apply_zombie_freeze();
    }
    if (g_app.cheats) {
        g_app.cheats->tick_finish_round();
        g_app.cheats->tick_triggerbot(g_app.world.state(), g_app.cfg, g_app.show_menu);
    }

    static bool logged_first_frame = false;
    if (g_app.show_menu) {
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
    } else if (g_app.menu_pause_sent) {
        /* Toggle pause again to resume the match when the menu closes. */
        ActionResult r = g_app.bridge.execute_console("pause", false);
        ZM_LOG_INFO("Menu closed: resume command %s", r.ok ? "submitted" : "failed");
        g_app.menu_pause_sent = false;
    }
    update_cursor(g_app.show_menu);

    /* ESP/HUD visuals, the FOV ring, custom crosshair, radar and perk badges
     * need ImGui frames even with the lobby closed (no input is routed to
     * ImGui or captured from the game while show_menu is false). */
    const WorldState &world_state = g_app.world.state();
    const bool esp_visible = world_state.valid &&
                             (g_app.cfg.esp_enabled || g_app.cfg.esp_crosshair ||
                              g_app.cfg.esp_radar ||
                              (g_app.cfg.aimbot_enabled && g_app.cfg.esp_fov_circle));
    bool badges_visible = false;
    if (!g_app.show_menu && g_app.bridge.perks_available()) {
        for (int i = 0; i < 8; ++i) {
            if (g_app.bridge.has_perk(i)) {
                badges_visible = true;
                break;
            }
        }
    }
    if (g_app.show_menu || esp_visible || badges_visible) {
        ImGui_ImplDX9_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        if (esp_visible) {
            g_app.esp.draw(world_state, g_app.cfg);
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
        if (!logged_first_frame && g_app.show_menu) {
            logged_first_frame = true;
            ZM_LOG_INFO("First overlay frame rendered successfully");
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
