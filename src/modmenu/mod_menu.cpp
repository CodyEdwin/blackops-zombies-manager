/*
 * mod_menu.cpp - Dear ImGui modded-lobby menu for Black Ops Zombies.
 *
 * Visual language (classic EnCoReV8 / BO1 modded-lobby reference):
 *   - right-side translucent dark panel, anchored from 65px below the top
 *     down to the bottom of a 900p screen;
 *   - flat, square red header bar (#AD0405) with a centered white bold title;
 *   - centered list rows, dim grey text when idle, bright white text on a
 *     translucent red selection bar when hovered/focused/selected;
 *   - bundled Alegreya Sans (embedded in the DLL) for the lobby typography.
 * All geometry is expressed in 900p pixels and multiplied by ui_scale() so
 * the layout stays proportional on 1080p/1440p/4K displays and honours the
 * user's overlay_scale setting.
 */
#include "mod_menu.hpp"

#include <windows.h>
#include <xinput.h>

#include "imgui.h"
#include "imgui_stdlib.h"
#include "aimbot.hpp"
#include "chams.hpp"
#include "log.hpp"
#include "overlay_fonts.hpp"
#include "zm_actions.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

struct ThemeDef {
    const char *id;
    const char *label;
    ImVec4 accent;
    ImVec4 accent_hover;
    ImVec4 accent_dim;
};

const ThemeDef kThemes[] = {
    { "reddot", "Red Dot (classic lobby)",
      ImVec4(0.68f, 0.016f, 0.020f, 1.00f), ImVec4(0.86f, 0.12f, 0.12f, 1.00f),
      ImVec4(0.30f, 0.03f, 0.035f, 1.00f) },
    { "midnight", "Midnight (toxic green)",
      ImVec4(0.62f, 1.00f, 0.36f, 1.00f), ImVec4(0.72f, 1.00f, 0.53f, 1.00f),
      ImVec4(0.12f, 0.23f, 0.14f, 1.00f) },
    { "emerald", "Emerald (teal)",
      ImVec4(0.28f, 0.94f, 0.80f, 1.00f), ImVec4(0.45f, 1.00f, 0.89f, 1.00f),
      ImVec4(0.08f, 0.22f, 0.21f, 1.00f) },
    { "amber", "Amber (orange)",
      ImVec4(1.00f, 0.69f, 0.28f, 1.00f), ImVec4(1.00f, 0.80f, 0.48f, 1.00f),
      ImVec4(0.24f, 0.16f, 0.06f, 1.00f) }
};

const ThemeDef &theme_for(const std::string &id)
{
    for (const ThemeDef &t : kThemes) {
        if (id == t.id) {
            return t;
        }
    }
    return kThemes[0];
}

std::string lower_copy(const std::string &s)
{
    std::string out = s;
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });
    return out;
}

bool contains_ci(const std::string &haystack, const std::string &needle)
{
    if (needle.empty()) {
        return true;
    }
    return lower_copy(haystack).find(lower_copy(needle)) != std::string::npos;
}

constexpr int kTabCount = 11;

/* Top-level lobby list; plain centered labels like the reference menu. */
const char *const kMainItems[kTabCount] = {
    "Player Menu", "Weapons Menu", "Zombies Menu", "Round Menu",
    "Perk Menu", "Teleport Menu", "Camera Menu", "Aimbot Menu",
    "ESP Menu", "Hotkeys", "Settings"
};

/* Submenu header titles (reference uses page titles such as "Main
 * Modifications" inside the red bar). */
const char *const kMenuTitles[kTabCount] = {
    "Player Modifications", "Weapons Menu", "Zombie Modifications",
    "Round Modifications", "Perk Modifications", "Teleport Menu",
    "Camera Modifications", "Aimbot Modifications", "ESP / Visuals",
    "Hotkeys", "Settings"
};

/* 900p reference geometry, measured from the EnCoReV8 capture (640x360 is
 * exactly 1/2.5 of 1600x900):
 *   panel x: 390..548 of 640 -> 397px wide, 230px from the right edge
 *   panel y: 26 of 360 -> 65px from the top, runs down to the screen bottom
 *   header : 38px of 360 -> 95px tall
 *   rows   : ~14.9px of 360 -> 37px pitch
 */
constexpr float kPanelWidth = 397.0f;
constexpr float kPanelRightMargin = 230.0f;
constexpr float kPanelTop = 65.0f;
constexpr float kHeaderHeight = 95.0f;
constexpr float kRowHeight = 37.0f;
constexpr float kFormPad = 14.0f;

bool is_classic_lobby(const ZMConfig &cfg)
{
    return cfg.theme == "reddot";
}

ImU32 header_color(const ZMConfig &cfg)
{
    if (is_classic_lobby(cfg)) {
        return IM_COL32(173, 4, 5, 255); /* sampled #AD0405 from the video */
    }
    const ThemeDef &t = theme_for(cfg.theme);
    return ImGui::ColorConvertFloat4ToU32(ImVec4(t.accent.x, t.accent.y, t.accent.z, 1.0f));
}

ImU32 selection_color(const ZMConfig &cfg)
{
    if (is_classic_lobby(cfg)) {
        /* Same red as the header at ~62% alpha; over the dark panel this
         * composites to the ~#6E0509 selection bar seen in the capture. */
        return IM_COL32(173, 4, 5, 158);
    }
    const ThemeDef &t = theme_for(cfg.theme);
    return ImGui::ColorConvertFloat4ToU32(ImVec4(t.accent.x, t.accent.y, t.accent.z, 0.48f));
}

ImU32 row_text_color(const ZMConfig &cfg, bool selected, bool dim)
{
    if (selected) {
        return IM_COL32(255, 255, 255, 255);
    }
    if (is_classic_lobby(cfg)) {
        /* Reference idle rows peak around RGB(95,100,105) over the dark
         * panel, which is white at ~42% alpha; unavailable rows are dimmer. */
        return dim ? IM_COL32(214, 218, 222, 64) : IM_COL32(214, 218, 222, 108);
    }
    return dim ? IM_COL32(220, 225, 230, 95) : IM_COL32(220, 225, 230, 170);
}

} /* namespace */

void mod_menu_apply_style(const ZMConfig &cfg)
{
    ImGuiStyle &style = ImGui::GetStyle();
    style = ImGuiStyle();
    const ThemeDef &theme = theme_for(cfg.theme);
    const bool classic = is_classic_lobby(cfg);

    /* The lobby panel draws its own full-width header, so the window has no
     * padding; submenu bodies add their own inner padding where needed. */
    style.WindowPadding = ImVec2(0.0f, 0.0f);
    style.FramePadding = ImVec2(10.0f, 5.0f);
    style.ItemSpacing = ImVec2(8.0f, 6.0f);
    style.ItemInnerSpacing = ImVec2(8.0f, 5.0f);
    style.CellPadding = ImVec2(8.0f, 5.0f);
    style.ScrollbarSize = classic ? 10.0f : 12.0f;
    style.GrabMinSize = classic ? 10.0f : 12.0f;
    style.WindowRounding = 4.0f;
    style.ChildRounding = 3.0f;
    style.FrameRounding = 4.0f;
    style.PopupRounding = 4.0f;
    style.ScrollbarRounding = 4.0f;
    style.GrabRounding = 3.0f;
    style.TabRounding = 4.0f;
    style.WindowBorderSize = 0.0f;
    style.ChildBorderSize = 0.0f;
    style.FrameBorderSize = 0.0f;
    style.TabBorderSize = 0.0f;
    style.WindowTitleAlign = ImVec2(0.0f, 0.5f);

    ImVec4 *c = style.Colors;
    c[ImGuiCol_Text] = ImVec4(0.93f, 0.95f, 0.94f, 1.00f);
    c[ImGuiCol_TextDisabled] = ImVec4(0.57f, 0.62f, 0.64f, 1.00f);
    c[ImGuiCol_WindowBg] = ImVec4(0.025f, 0.030f, 0.036f, cfg.overlay_opacity);
    c[ImGuiCol_ChildBg] = ImVec4(0.035f, 0.040f, 0.048f, 0.62f);
    c[ImGuiCol_PopupBg] = ImVec4(0.045f, 0.050f, 0.058f, 0.97f);
    c[ImGuiCol_Border] = ImVec4(0.18f, 0.20f, 0.23f, 1.00f);
    c[ImGuiCol_BorderShadow] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    c[ImGuiCol_FrameBg] = ImVec4(0.075f, 0.11f, 0.13f, 1.00f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.11f, 0.16f, 0.19f, 1.00f);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.13f, 0.19f, 0.22f, 1.00f);
    c[ImGuiCol_TitleBg] = ImVec4(0.035f, 0.050f, 0.060f, 1.00f);
    c[ImGuiCol_TitleBgActive] = ImVec4(0.050f, 0.085f, 0.080f, 1.00f);
    c[ImGuiCol_TitleBgCollapsed] = ImVec4(0.035f, 0.050f, 0.060f, 0.90f);
    c[ImGuiCol_MenuBarBg] = ImVec4(0.045f, 0.065f, 0.078f, 1.00f);
    c[ImGuiCol_ScrollbarBg] = ImVec4(0.035f, 0.050f, 0.060f, 0.70f);
    c[ImGuiCol_ScrollbarGrab] = ImVec4(0.15f, 0.24f, 0.27f, 1.00f);
    c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.22f, 0.34f, 0.38f, 1.00f);
    c[ImGuiCol_ScrollbarGrabActive] = theme.accent;
    c[ImGuiCol_CheckMark] = theme.accent;
    c[ImGuiCol_SliderGrab] = theme.accent;
    c[ImGuiCol_SliderGrabActive] = theme.accent_hover;
    c[ImGuiCol_Button] = ImVec4(0.10f, 0.16f, 0.19f, 1.00f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.15f, 0.24f, 0.26f, 1.00f);
    c[ImGuiCol_ButtonActive] = theme.accent_dim;
    c[ImGuiCol_Header] = ImVec4(0.10f, 0.17f, 0.19f, 1.00f);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.13f, 0.24f, 0.23f, 1.00f);
    c[ImGuiCol_HeaderActive] = theme.accent_dim;
    c[ImGuiCol_Separator] = ImVec4(0.14f, 0.21f, 0.24f, 1.00f);
    c[ImGuiCol_SeparatorHovered] = theme.accent_dim;
    c[ImGuiCol_SeparatorActive] = theme.accent;
    c[ImGuiCol_ResizeGrip] = ImVec4(0.14f, 0.21f, 0.24f, 0.50f);
    c[ImGuiCol_ResizeGripHovered] = theme.accent_dim;
    c[ImGuiCol_ResizeGripActive] = theme.accent;
    c[ImGuiCol_Tab] = ImVec4(0.06f, 0.09f, 0.11f, 1.00f);
    c[ImGuiCol_TabHovered] = ImVec4(0.12f, 0.21f, 0.20f, 1.00f);
    c[ImGuiCol_TabSelected] = ImVec4(0.10f, 0.19f, 0.16f, 1.00f);
    c[ImGuiCol_TabSelectedOverline] = theme.accent;
    c[ImGuiCol_TabDimmed] = ImVec4(0.05f, 0.08f, 0.09f, 1.00f);
    c[ImGuiCol_TabDimmedSelected] = ImVec4(0.08f, 0.14f, 0.13f, 1.00f);
    c[ImGuiCol_TabDimmedSelectedOverline] = theme.accent_dim;
    c[ImGuiCol_PlotLines] = theme.accent;
    c[ImGuiCol_PlotLinesHovered] = theme.accent_hover;
    c[ImGuiCol_TableHeaderBg] = ImVec4(0.07f, 0.10f, 0.12f, 1.00f);
    c[ImGuiCol_TableBorderStrong] = ImVec4(0.14f, 0.21f, 0.24f, 1.00f);
    c[ImGuiCol_TableBorderLight] = ImVec4(0.10f, 0.15f, 0.17f, 1.00f);
    c[ImGuiCol_TableRowBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    c[ImGuiCol_TableRowBgAlt] = ImVec4(1.0f, 1.0f, 1.0f, 0.025f);
    c[ImGuiCol_TextSelectedBg] = ImVec4(theme.accent.x, theme.accent.y, theme.accent.z, 0.35f);
    c[ImGuiCol_ModalWindowDimBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.55f);

    /* Classic lobby palette: flat edges, near-black translucent panel, deep
     * red header/selection/actions, grey borders and white text. */
    if (classic) {
        style.WindowRounding = 0.0f;
        style.ChildRounding = 0.0f;
        style.FrameRounding = 0.0f;
        style.PopupRounding = 0.0f;
        style.ScrollbarRounding = 0.0f;
        style.GrabRounding = 0.0f;
        style.TabRounding = 0.0f;
        c[ImGuiCol_Text] = ImVec4(0.92f, 0.93f, 0.94f, 1.00f);
        c[ImGuiCol_TextDisabled] = ImVec4(0.60f, 0.62f, 0.64f, 1.00f);
        /* Panel depth: measured ~0.6 alpha of near-black over the game. */
        c[ImGuiCol_WindowBg] = ImVec4(0.030f, 0.035f, 0.040f, cfg.overlay_opacity * 0.75f);
        c[ImGuiCol_ChildBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
        c[ImGuiCol_PopupBg] = ImVec4(0.045f, 0.050f, 0.055f, 0.98f);
        c[ImGuiCol_Border] = ImVec4(0.25f, 0.25f, 0.27f, 0.35f);
        c[ImGuiCol_FrameBg] = ImVec4(0.10f, 0.10f, 0.11f, 0.92f);
        c[ImGuiCol_FrameBgHovered] = ImVec4(0.30f, 0.04f, 0.045f, 0.95f);
        c[ImGuiCol_FrameBgActive] = ImVec4(0.45f, 0.04f, 0.05f, 0.95f);
        c[ImGuiCol_Button] = ImVec4(0.12f, 0.12f, 0.13f, 0.95f);
        c[ImGuiCol_ButtonHovered] = ImVec4(0.68f, 0.016f, 0.02f, 0.92f);
        c[ImGuiCol_ButtonActive] = ImVec4(0.52f, 0.012f, 0.016f, 0.95f);
        c[ImGuiCol_Header] = ImVec4(0.68f, 0.016f, 0.02f, 0.35f);
        c[ImGuiCol_HeaderHovered] = ImVec4(0.68f, 0.016f, 0.02f, 0.62f);
        c[ImGuiCol_HeaderActive] = ImVec4(0.68f, 0.016f, 0.02f, 0.78f);
        c[ImGuiCol_CheckMark] = ImVec4(0.95f, 0.18f, 0.18f, 1.00f);
        c[ImGuiCol_SliderGrab] = ImVec4(0.80f, 0.08f, 0.09f, 1.00f);
        c[ImGuiCol_SliderGrabActive] = ImVec4(0.95f, 0.20f, 0.20f, 1.00f);
        c[ImGuiCol_ScrollbarBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.25f);
        c[ImGuiCol_ScrollbarGrab] = ImVec4(0.55f, 0.07f, 0.08f, 0.85f);
        c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.70f, 0.08f, 0.09f, 0.95f);
        c[ImGuiCol_ScrollbarGrabActive] = ImVec4(0.85f, 0.10f, 0.10f, 1.00f);
        c[ImGuiCol_Separator] = ImVec4(0.34f, 0.35f, 0.37f, 0.55f);
        c[ImGuiCol_TableHeaderBg] = ImVec4(0.08f, 0.08f, 0.09f, 0.92f);
        c[ImGuiCol_TableBorderStrong] = ImVec4(0.28f, 0.29f, 0.31f, 0.55f);
        c[ImGuiCol_TableBorderLight] = ImVec4(0.22f, 0.23f, 0.25f, 0.40f);
        c[ImGuiCol_TextSelectedBg] = ImVec4(0.68f, 0.016f, 0.02f, 0.55f);
        c[ImGuiCol_ModalWindowDimBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.55f);
    }

    style.ScaleAllSizes(cfg.overlay_scale);
    ImGui::GetIO().FontGlobalScale = cfg.overlay_scale;
}

ModMenu::ModMenu(Cheats &cheats, HotkeyManager &hotkeys, ZMConfig &cfg, GameBridge &bridge,
                 const Aimbot *aimbot)
    : cheats_(cheats), hotkeys_(hotkeys), cfg_(cfg), bridge_(bridge), aimbot_(aimbot)
{
}

float ModMenu::ui_scale() const
{
    float s = (float)cfg_.overlay_scale * (ImGui::GetIO().DisplaySize.y / 900.0f);
    return s > 0.35f ? s : 0.35f;
}

float ModMenu::form_avail() const
{
    const float w = ImGui::GetContentRegionAvail().x - kFormPad * ui_scale();
    return w > 40.0f ? w : 40.0f;
}

void ModMenu::notify(const std::string &message, bool error)
{
    if (message.empty()) {
        return;
    }
    Toast toast;
    toast.message = message;
    toast.error = error;
    toast.expire_at = ImGui::GetTime() + (error ? 5.0 : 3.5);
    toasts_.push_back(toast);
    if (toasts_.size() > 5) {
        toasts_.pop_front();
    }
    ZM_LOG_INFO("Action [%s]: %s", error ? "error" : "ok", message.c_str());
}

void ModMenu::action(const ActionResult &result)
{
    notify(result.message, !result.ok);
}

bool ModMenu::console_ready() const
{
    return bridge_.console_available();
}

void ModMenu::run_console_sequence(const char *label, std::initializer_list<const char *> cmds)
{
    if (!console_ready()) {
        notify("Console bridge unavailable: enable Developer console in the launcher and relaunch", true);
        return;
    }
    int queued = 0;
    for (const char *cmd : cmds) {
        ActionResult r = bridge_.execute_console(cmd);
        if (!r.ok) {
            notify(r.message, true);
            return;
        }
        queued++;
    }
    char buf[256];
    snprintf(buf, sizeof(buf), "%s: queued %d console command(s)", label, queued);
    notify(buf, false);
}

void ModMenu::note(const char *text, bool warning)
{
    if (warning) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.93f, 0.73f, 0.42f, 1.0f));
        ImGui::TextWrapped("%s", text);
        ImGui::PopStyleColor();
    } else {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.66f, 0.68f, 0.70f, 1.0f));
        ImGui::TextWrapped("%s", text);
        ImGui::PopStyleColor();
    }
}

void ModMenu::on_menu_opened()
{
    /* Always start at the main lobby list; the previous submenu is dropped on
     * close so reopening the lobby behaves like a fresh mod menu. */
    selected_tab_ = -1;
    main_selected_ = 0;
    menu_needs_focus_ = true;
    submenu_focus_first_ = false;
    mouse_moved_ = false;
    mouse_pos_valid_ = false;
    menu_open_time_ = ImGui::GetTime();
    prev_gamepad_buttons_ = 0;
    controller_seen_ = false;
    /* ImGui only runs frames while the lobby is open, so keys released while
     * it was closed (e.g. Escape that closed the lobby) would still look held
     * on the first frame after reopening. Release all stale input state. */
    if (ImGui::GetCurrentContext() != nullptr) {
        ImGui::GetIO().ClearInputKeys();
    }
}

void ModMenu::poll_controller(bool &show_menu)
{
    XINPUT_STATE state;
    memset(&state, 0, sizeof(state));
    int slot = -1;
    for (DWORD i = 0; i < XUSER_MAX_COUNT; ++i) {
        if (XInputGetState(i, &state) == ERROR_SUCCESS) {
            slot = (int)i;
            break;
        }
    }
    if (slot < 0) {
        prev_gamepad_buttons_ = 0;
        controller_seen_ = false;
        return;
    }
    if (!controller_seen_) {
        controller_seen_ = true;
        ZM_LOG_INFO("Controller connected on XInput slot %d", slot);
    }
    unsigned short buttons = state.Gamepad.wButtons;
    unsigned short pressed = (unsigned short)(buttons & ~prev_gamepad_buttons_);
    prev_gamepad_buttons_ = buttons;
    if (hotkeys_.capturing()) {
        return;
    }

    if (selected_tab_ < 0) {
        /* Top-level lobby list: D-pad moves the red selection bar, A opens
         * the highlighted menu, B closes the lobby. */
        if (pressed & XINPUT_GAMEPAD_DPAD_UP) {
            main_selected_ = (main_selected_ + kTabCount - 1) % kTabCount;
        }
        if (pressed & XINPUT_GAMEPAD_DPAD_DOWN) {
            main_selected_ = (main_selected_ + 1) % kTabCount;
        }
        if (pressed & XINPUT_GAMEPAD_A) {
            selected_tab_ = main_selected_;
            submenu_focus_first_ = true;
        }
        if (pressed & XINPUT_GAMEPAD_B) {
            show_menu = false;
            ZM_LOG_INFO("Controller B pressed: closing mod lobby");
        }
    } else {
        /* Submenu: B goes back to the lobby list; LB/RB cycle categories.
         * D-pad/A navigation inside the page is handled by ImGui's gamepad
         * navigation on the submenu's real widgets/rows. */
        if (pressed & XINPUT_GAMEPAD_B) {
            selected_tab_ = -1;
        }
        if (pressed & XINPUT_GAMEPAD_LEFT_SHOULDER) {
            selected_tab_ = (selected_tab_ + kTabCount - 1) % kTabCount;
        }
        if (pressed & XINPUT_GAMEPAD_RIGHT_SHOULDER) {
            selected_tab_ = (selected_tab_ + 1) % kTabCount;
        }
    }
}

void ModMenu::draw_lobby_header(const char *title)
{
    const float s = ui_scale();
    const float width = ImGui::GetWindowWidth();
    const float height = kHeaderHeight * s;
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList *dl = ImGui::GetWindowDrawList();

    dl->AddRectFilled(p, ImVec2(p.x + width, p.y + height), header_color(cfg_));
    ImGui::PushFont(overlay::fonts().title);
    const ImVec2 text_size = ImGui::CalcTextSize(title);
    dl->AddText(ImVec2(p.x + (width - text_size.x) * 0.5f,
                       p.y + (height - text_size.y) * 0.5f),
                IM_COL32(255, 255, 255, 255), title);
    ImGui::PopFont();

    /* Reserve the header area and park the cursor flush at its bottom edge
     * (no ItemSpacing gap) so rows/submenus start directly under the red bar. */
    ImGui::Dummy(ImVec2(width, height));
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + height));
}

bool ModMenu::lobby_row(const char *label, bool enabled, bool dim, bool selected)
{
    const float s = ui_scale();
    const float row_h = kRowHeight * s;
    const float width = ImGui::GetContentRegionAvail().x;
    const ImVec2 p = ImGui::GetCursorScreenPos();

    ImGui::PushID(label);
    bool pressed = false;
    if (enabled) {
        pressed = ImGui::InvisibleButton("##row", ImVec2(width, row_h));
    } else {
        ImGui::BeginDisabled();
        (void)ImGui::InvisibleButton("##row", ImVec2(width, row_h));
        ImGui::EndDisabled();
    }
    const bool hovered = enabled && mouse_moved_ &&
                         (ImGui::IsItemHovered() || ImGui::IsItemActive());
    const bool focused = enabled && ImGui::IsItemFocused();
    ImGui::PopID();

    const bool highlight = selected || pressed || hovered || focused;
    ImDrawList *dl = ImGui::GetWindowDrawList();
    if (highlight) {
        dl->AddRectFilled(p, ImVec2(p.x + width, p.y + row_h), selection_color(cfg_));
    }
    const ImVec2 ts = ImGui::CalcTextSize(label);
    dl->AddText(ImVec2(p.x + (width - ts.x) * 0.5f, p.y + (row_h - ts.y) * 0.5f),
                row_text_color(cfg_, highlight, dim || !enabled), label);

    /* Remove the inter-item vertical gap so consecutive rows form the tight
     * vertical stack shown in the reference menu. */
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + row_h));
    return pressed;
}

void ModMenu::draw_main_menu(bool &show_menu)
{
    const float s = ui_scale();
    draw_lobby_header("Zombies Manager v" ZM_VERSION);

    if (!hotkeys_.capturing()) {
        if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) {
            main_selected_ = (main_selected_ + kTabCount - 1) % kTabCount;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) {
            main_selected_ = (main_selected_ + 1) % kTabCount;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)) {
            selected_tab_ = main_selected_;
            submenu_focus_first_ = true;
            return;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            show_menu = false;
            return;
        }
    }
    if (main_selected_ < 0 || main_selected_ >= kTabCount) {
        main_selected_ = 0;
    }

    const float row_h = kRowHeight * s;
    const float width = ImGui::GetWindowWidth();
    ImDrawList *dl = ImGui::GetWindowDrawList();
    for (int i = 0; i < kTabCount; ++i) {
        const ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::PushID(i);
        ImGui::InvisibleButton("##lobby_item", ImVec2(width, row_h));
        const bool hovered = ImGui::IsItemHovered();
        const bool clicked = ImGui::IsItemClicked();
        ImGui::PopID();
        if (hovered && mouse_moved_) {
            main_selected_ = i;
        }
        const bool selected = (i == main_selected_);
        if (selected) {
            dl->AddRectFilled(p, ImVec2(p.x + width, p.y + row_h), selection_color(cfg_));
        }
        const char *label = kMainItems[i];
        const ImVec2 ts = ImGui::CalcTextSize(label);
        dl->AddText(ImVec2(p.x + (width - ts.x) * 0.5f, p.y + (row_h - ts.y) * 0.5f),
                    row_text_color(cfg_, selected, false), label);
        ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + row_h));
        if (clicked) {
            main_selected_ = i;
            selected_tab_ = i;
            submenu_focus_first_ = true;
            return;
        }
    }
}

void ModMenu::draw_submenu(bool &show_menu)
{
    (void)show_menu;
    if (selected_tab_ < 0 || selected_tab_ >= kTabCount) {
        selected_tab_ = -1;
        return;
    }
    const float s = ui_scale();
    draw_lobby_header(kMenuTitles[selected_tab_]);
    if (!hotkeys_.capturing() && ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        /* Leave exactly one level per key press: Escape inside a submenu goes
         * back to the main list, Escape on the main list closes the lobby. */
        selected_tab_ = -1;
        return;
    }

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 8.0f * s));
    ImGui::PushID(selected_tab_);
    if (ImGui::BeginChild("##sub_body", ImVec2(0.0f, 0.0f), ImGuiChildFlags_NavFlattened)) {
        if (submenu_focus_first_) {
            /* Always open a submenu scrolled to the top; otherwise a
             * previously clicked row keeps nav focus and ImGui restores the
             * old scroll offset on the next visit. */
            ImGui::SetScrollY(0.0f);
            ImGui::SetWindowFocus();
            submenu_focus_first_ = false;
        }
        if (hotkeys_.capturing()) {
            ImGui::PushFont(overlay::fonts().small);
            ImGui::Indent(kFormPad * s);
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.98f, 0.74f, 0.38f, 1.0f));
            ImGui::TextWrapped("Capturing hotkey for '%s' - press a key combination, or Esc to cancel.",
                               zm_hotkey_config_key((ZmActionId)hotkeys_.capture_action()));
            ImGui::PopStyleColor();
            ImGui::Unindent(kFormPad * s);
            ImGui::PopFont();
            ImGui::Spacing();
        }
        switch (selected_tab_) {
        case 0: draw_player_tab(); break;
        case 1: draw_weapons_tab(); break;
        case 2: draw_zombies_tab(); break;
        case 3: draw_round_tab(); break;
        case 4: draw_perks_tab(); break;
        case 5: draw_teleport_tab(); break;
        case 6: draw_camera_tab(); break;
        case 7: draw_aimbot_tab(); break;
        case 8: draw_esp_tab(); break;
        case 9: draw_hotkeys_tab(); break;
        case 10: draw_settings_tab(); break;
        default: break;
        }
        ImGui::Spacing();
        if (lobby_row("Back")) {
            selected_tab_ = -1;
        }
        ImGui::Spacing();
    }
    ImGui::EndChild();
    ImGui::PopID();
    ImGui::PopStyleVar();
}

void ModMenu::draw(bool &show_menu)
{
    ImGuiIO &io = ImGui::GetIO();

    /* Opaque backdrop so the menu is the only thing on screen: the engine's
     * own pause screen (brought up by the "pause" console command) and the
     * game view are hidden behind it. */
    ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0.0f, 0.0f), io.DisplaySize,
                                                  IM_COL32(8, 6, 5, 255));

    /* Controller navigation of the lobby/submenus. */
    poll_controller(show_menu);
    if (selected_tab_ >= kTabCount) {
        selected_tab_ = -1;
    }

    /* Arm pointer hover selection only after the cursor really moves. The
     * first 250 ms are ignored because Wine recentres the pointer when the
     * cursor is released on menu open. */
    const ImVec2 mouse = io.MousePos;
    const double now = ImGui::GetTime();
    if (!mouse_pos_valid_ || now - menu_open_time_ < 0.25) {
        mouse_pos_valid_ = true;
        mouse_last_x_ = mouse.x;
        mouse_last_y_ = mouse.y;
    } else if (fabsf(mouse.x - mouse_last_x_) > 2.0f || fabsf(mouse.y - mouse_last_y_) > 2.0f) {
        mouse_moved_ = true;
        mouse_last_x_ = mouse.x;
        mouse_last_y_ = mouse.y;
    }

    const float s = ui_scale();
    const float win_w = kPanelWidth * s;
    const float win_h = io.DisplaySize.y - kPanelTop * s;
    ImGui::SetNextWindowSize(ImVec2(win_w, win_h), ImGuiCond_Always);
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - kPanelRightMargin * s - win_w,
                                   kPanelTop * s),
                            ImGuiCond_Always);
    if (menu_needs_focus_) {
        ImGui::SetNextWindowFocus();
        menu_needs_focus_ = false;
    }

    bool open = true;
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
                             ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                             ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                             ImGuiWindowFlags_NoSavedSettings;
    if (selected_tab_ < 0) {
        /* The main list handles keyboard/gamepad input itself; NoNav stops
         * ImGui from also activating the invisible row behind our back. */
        flags |= ImGuiWindowFlags_NoNav;
    }

    ImGui::PushFont(overlay::fonts().ui);
    if (ImGui::Begin("##zombies_lobby", &open, flags)) {
        if (selected_tab_ < 0) {
            draw_main_menu(show_menu);
        } else {
            draw_submenu(show_menu);
        }
    }
    ImGui::End();
    ImGui::PopFont();

    if (!open) {
        show_menu = false;
    }
    draw_toasts();
}

/* ------------------------------------------------------------------------- */
/* Player tab                                                                */
/* ------------------------------------------------------------------------- */

void ModMenu::draw_player_tab()
{
    const float s = ui_scale();
    const bool console = console_ready();
    const bool points = cheats_.points_supported();

    if (lobby_row(cheats_.god_on ? "Toggle Godmode (ON)" : "Toggle Godmode (OFF)", console)) {
        action(cheats_.toggle_god());
    }
    if (lobby_row(cheats_.noclip_on ? "Toggle Noclip (ON)" : "Toggle Noclip (OFF)", console)) {
        action(cheats_.toggle_noclip());
    }
    if (lobby_row(cfg_.player_infinite_sprint ? "Infinite Sprint (ON)" : "Infinite Sprint (OFF)")) {
        cfg_.player_infinite_sprint = !cfg_.player_infinite_sprint;
        config_save_player(cfg_);
    }
    if (lobby_row(cfg_.player_no_fall_damage ? "No Fall Damage (ON)" : "No Fall Damage (OFF)")) {
        cfg_.player_no_fall_damage = !cfg_.player_no_fall_damage;
        config_save_player(cfg_);
    }
    if (lobby_row(cfg_.player_no_recoil ? "No Recoil (ON)" : "No Recoil (OFF)")) {
        cfg_.player_no_recoil = !cfg_.player_no_recoil;
        config_save_player(cfg_);
    }
    if (lobby_row(cfg_.player_no_sway ? "No Weapon Sway (ON)" : "No Weapon Sway (OFF)")) {
        cfg_.player_no_sway = !cfg_.player_no_sway;
        config_save_player(cfg_);
    }
    if (lobby_row(cfg_.player_super_jump ? "Super Jump (ON)" : "Super Jump (OFF)")) {
        cfg_.player_super_jump = !cfg_.player_super_jump;
        config_save_player(cfg_);
    }
    if (lobby_row("Add 500 Points", true, !points)) {
        action(cheats_.add_points(500));
    }
    if (lobby_row("Add 1000 Points", true, !points)) {
        action(cheats_.add_points(1000));
    }
    if (lobby_row("Add 5000 Points", true, !points)) {
        action(cheats_.add_points(5000));
    }
    if (lobby_row("Add 10000 Points", true, !points)) {
        action(cheats_.add_points(10000));
    }
    if (lobby_row("Set Points To Value", true, !points)) {
        action(cheats_.set_points(cheats_.points_input));
    }

    ImGui::PushFont(overlay::fonts().small);
    ImGui::Indent(kFormPad * s);
    ImGui::Spacing();
    if (!console) {
        note("Console bridge disabled: enable 'Developer console' in the launcher and relaunch.", true);
    }
    ImGui::SetNextItemWidth(150.0f * s);
    ImGui::InputInt("Points value", &cheats_.points_input, 100, 1000);
    if (!points) {
        note("Points editing needs a verified local-player pointer path for this build "
             "(see docs/offset-research.md; no offsets are guessed).", true);
    }
    ImGui::TextUnformatted("Player speed multiplier (g_speed)");
    float speed_mult = (float)cfg_.player_speed_mult;
    ImGui::SetNextItemWidth(form_avail());
    if (ImGui::SliderFloat("##player_speed_mult", &speed_mult, 1.0f, 3.0f, "%.2fx")) {
        cfg_.player_speed_mult = speed_mult;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        config_save_player(cfg_);
    }
    ImGui::TextUnformatted("Melee range multiplier");
    float melee = (float)cfg_.player_melee_mult;
    ImGui::SetNextItemWidth(form_avail());
    if (ImGui::SliderFloat("##player_melee_mult", &melee, 1.0f, 5.0f, "%.2fx")) {
        cfg_.player_melee_mult = melee;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        config_save_player(cfg_);
    }
    ImGui::TextUnformatted("Melee width multiplier");
    float melee_width = (float)cfg_.player_melee_width_mult;
    ImGui::SetNextItemWidth(form_avail());
    if (ImGui::SliderFloat("##player_melee_width_mult", &melee_width, 1.0f, 5.0f, "%.2fx")) {
        cfg_.player_melee_width_mult = melee_width;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        config_save_player(cfg_);
    }
    ImGui::TextUnformatted("Jump strength multiplier");
    float jump_mult = (float)cfg_.player_jump_mult;
    ImGui::SetNextItemWidth(form_avail());
    if (ImGui::SliderFloat("##player_jump_mult", &jump_mult, 1.0f, 4.0f, "%.2fx")) {
        cfg_.player_jump_mult = jump_mult;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        config_save_player(cfg_);
    }
    ImGui::TextUnformatted("Sprint speed scale");
    float sprint_scale = (float)cfg_.player_sprint_speed_scale;
    ImGui::SetNextItemWidth(form_avail());
    if (ImGui::SliderFloat("##player_sprint_speed_scale", &sprint_scale, 1.0f, 3.0f, "%.2fx")) {
        cfg_.player_sprint_speed_scale = sprint_scale;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        config_save_player(cfg_);
    }
    ImGui::TextUnformatted("Strafe speed scale");
    float strafe_scale = (float)cfg_.player_strafe_speed_scale;
    ImGui::SetNextItemWidth(form_avail());
    if (ImGui::SliderFloat("##player_strafe_speed_scale", &strafe_scale, 0.5f, 1.5f, "%.2fx")) {
        cfg_.player_strafe_speed_scale = strafe_scale;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        config_save_player(cfg_);
    }
    ImGui::TextUnformatted("Backpedal speed scale");
    float back_scale = (float)cfg_.player_back_speed_scale;
    ImGui::SetNextItemWidth(form_avail());
    if (ImGui::SliderFloat("##player_back_speed_scale", &back_scale, 0.5f, 1.5f, "%.2fx")) {
        cfg_.player_back_speed_scale = back_scale;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        config_save_player(cfg_);
    }
    ImGui::TextDisabled("Build profile v%s  |  Console: %s  |  Player offsets: %s",
                        ZM_VERSION, console ? "ready" : "disabled",
                        points ? "verified" : "not verified");
    ImGui::Unindent(kFormPad * s);
    ImGui::PopFont();
}

/* ------------------------------------------------------------------------- */
/* Weapons tab                                                               */
/* ------------------------------------------------------------------------- */

void ModMenu::draw_weapons_tab()
{
    const float s = ui_scale();
    const bool console = console_ready();

    /* Ammo controls sit at the top so they are always reachable without
     * scrolling past the full weapon list. */
    if (lobby_row("Refill Ammo Now", console)) {
        action(cheats_.max_ammo());
    }
    if (lobby_row(cfg_.unlimited_ammo ? "Unlimited Ammo (ON)" : "Unlimited Ammo (OFF)")) {
        cfg_.unlimited_ammo = !cfg_.unlimited_ammo;
        config_save_weapons(cfg_);
    }
    if (lobby_row(cfg_.shoot_through_walls ? "Shoot Through Walls (ON)"
                                           : "Shoot Through Walls (OFF)")) {
        cfg_.shoot_through_walls = !cfg_.shoot_through_walls;
        config_save_weapons(cfg_);
    }    int weapon_count = 0;
    const WeaponOption *weapon_list = Cheats::weapons(weapon_count);
    if (weapon_list == nullptr) {
        weapon_count = 0;
    }
    for (int i = 0; i < weapon_count; ++i) {
        if (lobby_row(weapon_list[i].label, console)) {
            cheats_.selected_weapon = i;
            action(cheats_.give_weapon(weapon_list[i].id, false));
        }
    }
    if (lobby_row("Give Upgraded Starter Pack", console)) {
        run_console_sequence("Upgraded starter pack",
                             { "give m1911_upgraded_zm", "give mp5k_upgraded_zm" });
    }
    if (lobby_row("Give Ray Gun + Monkey Bombs", console)) {
        run_console_sequence("Wonder pack",
                             { "give ray_gun_zm", "give zombie_cymbal_monkey" });
    }

    ImGui::PushFont(overlay::fonts().small);
    ImGui::Indent(kFormPad * s);
    ImGui::Spacing();
    if (weapon_count > 0 && cheats_.selected_weapon >= 0 &&
        cheats_.selected_weapon < weapon_count) {
        ImGui::TextDisabled("Selected for F5: %s  (%s)",
                            weapon_list[cheats_.selected_weapon].label,
                            weapon_list[cheats_.selected_weapon].id);
    }
    ImGui::TextUnformatted("Magazine Size (Unlimited Ammo clip count)");
    int mag = cfg_.magazine_size;
    ImGui::SetNextItemWidth(form_avail());
    if (ImGui::SliderInt("##magazine_size", &mag, 20, 999)) {
        cfg_.magazine_size = mag;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        config_save_weapons(cfg_);
    }
    note("Refill Ammo Now runs the console 'give ammo' command. Unlimited Ammo "
         "hooks the engine ammo clamp so each shot leaves the clip at Magazine "
         "Size; turning it off restores normal ammo.");
    ImGui::TextDisabled("Custom weapon id");
    ImGui::SetNextItemWidth(form_avail());
    ImGui::InputText("##custom_weapon_id", &cheats_.custom_weapon_id);
    const float half = (form_avail() - 8.0f * s) * 0.5f;
    if (ImGui::Button("Give Custom", ImVec2(half, 0.0f)) && !cheats_.custom_weapon_id.empty()) {
        action(cheats_.give_weapon(cheats_.custom_weapon_id, false));
    }
    ImGui::SameLine();
    if (ImGui::Button("Give Custom Upgraded", ImVec2(half, 0.0f)) &&
        !cheats_.custom_weapon_id.empty()) {
        action(cheats_.give_weapon(cheats_.custom_weapon_id, true));
    }
    note("Click any weapon row to give it immediately. Base weapons and their "
         "Pack-a-Punch variants are listed together; ids follow BO1 Zombies "
         "asset names (Olympia = rottweil72_zm, Stakeout = ithaca_zm).");
    ImGui::Unindent(kFormPad * s);
    ImGui::PopFont();
}

/* ------------------------------------------------------------------------- */
/* Zombies tab                                                               */
/* ------------------------------------------------------------------------- */

void ModMenu::draw_zombies_tab()
{
    const float s = ui_scale();
    const bool console = console_ready();

    if (lobby_row("Zombies Ignore Me (notarget)", console)) {
        action(cheats_.console_command("notarget"));
    }
    if (lobby_row("Quick Restart (fast_restart)", console)) {
        action(cheats_.quick_restart());
    }
    if (lobby_row("Kill All Zombies")) {
        action(cheats_.kill_zombies());
    }
    if (lobby_row("Weaken Zombies To 1 HP")) {
        action(cheats_.weaken_zombies());
    }
    if (lobby_row(cheats_.freeze_zombies_on ? "Freeze Zombies (ON)" : "Freeze Zombies (OFF)")) {
        action(cheats_.toggle_freeze_zombies());
    }
    if (lobby_row("Nuke: Kill All + 400 Points")) {
        action(cheats_.powerup_nuke());
    }
    if (lobby_row("Max Ammo (give ammo)", console)) {
        action(cheats_.powerup_max_ammo());
    }
    if (lobby_row(cheats_.instakill_active() ? "Insta-Kill (ACTIVE, click to end)"
                                             : "Insta-Kill (30 s, damage x100)")) {
        action(cheats_.toggle_instakill());
    }

    ImGui::PushFont(overlay::fonts().small);
    ImGui::Indent(kFormPad * s);
    ImGui::Spacing();
    note("notarget toggles zombie target acquisition via the developer console. "
         "Kill All deals lethal engine damage to every alive zombie (normal "
         "deaths, points and round advance); Weaken Zombies sets health to 1 HP; "
         "Freeze Zombies pins every alive zombie at its current position every "
         "frame until switched off.");
    ImGui::TextUnformatted("Zombie health multiplier (1.0x - 10.0x)");
    float health_mult = (float)cfg_.zombie_health_multiplier;
    ImGui::SetNextItemWidth(form_avail());
    if (ImGui::SliderFloat("##zombie_health_multiplier", &health_mult, 1.0f, 10.0f, "%.2fx")) {
        cfg_.zombie_health_multiplier = health_mult;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        config_save_zombies(cfg_);
    }
    ImGui::TextUnformatted("Zombie damage multiplier (1.0x - 100.0x)");
    float damage_mult = (float)cfg_.zombie_damage_multiplier;
    ImGui::SetNextItemWidth(form_avail());
    if (ImGui::SliderFloat("##zombie_damage_multiplier", &damage_mult, 1.0f, 100.0f, "%.1fx")) {
        cfg_.zombie_damage_multiplier = damage_mult;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        config_save_zombies(cfg_);
    }
    note("Health multiplier scales each living zombie's max/current health from "
         "its spawn value (Weaken Zombies' 1 HP is left alone). Damage multiplier "
         "scales every hit your weapons deal to zombies through the G_Damage hook.");
    note("Power-up actions apply the effect directly instead of spawning a pickup: "
         "Nuke clears the wave and adds 400 points; Max Ammo runs 'give ammo'; "
         "Insta-Kill boosts your zombie damage to x100 for 30 seconds.");
    note("Actual power-up entity spawning and stop-spawning are not implemented yet.", true);
    ImGui::Unindent(kFormPad * s);
    ImGui::PopFont();
}

/* ------------------------------------------------------------------------- */
/* Round tab                                                                 */
/* ------------------------------------------------------------------------- */

void ModMenu::draw_round_tab()
{
    const float s = ui_scale();
    const bool supported = cheats_.round_supported();

    if (lobby_row("Next Round (Finish Current Round)", true, !supported)) {
        action(cheats_.next_round());
    }

    ImGui::PushFont(overlay::fonts().small);
    ImGui::Indent(kFormPad * s);
    ImGui::Spacing();
    if (supported) {
        ImGui::Text("Living zombies: %d", bridge_.alive_zombie_count());
        note("Next Round finishes the current round by killing every living "
             "zombie with real engine damage, so the round script runs its "
             "normal end-of-round tally and starts the following round.");
    } else {
        note("Round advancement needs the verified entity/G_Damage path for this build "
             "(see docs/offset-research.md).", true);
    }
    note("Directly setting an arbitrary round number is not supported: the script "
         "VM keeps level.round_number in a map-dependent heap block, so nothing is "
         "guessed or overwritten.");
    ImGui::Unindent(kFormPad * s);
    ImGui::PopFont();
}

/* ------------------------------------------------------------------------- */
/* Perks tab                                                                 */
/* ------------------------------------------------------------------------- */

void ModMenu::draw_perks_tab()
{
    const float s = ui_scale();
    const bool supported = cheats_.perks_supported();

    /* Refresh the ON/OFF labels from the live perk bits so the menu always
     * reflects the real client state (including perks lost on death). */
    const int count = Cheats::perk_count();
    if (supported) {
        for (int i = 0; i < count; ++i) {
            cheats_.perk_active[i] = bridge_.has_perk(i);
        }
    }

    if (lobby_row("Grant All Perks", true, !supported)) {
        action(cheats_.all_perks());
    }
    for (int i = 0; i < count; ++i) {
        char label[64];
        snprintf(label, sizeof(label), "%s%s", Cheats::perk_name(i),
                 (supported && cheats_.perk_active[i]) ? " (ON)" : "");
        if (lobby_row(label, true, !supported)) {
            action(cheats_.grant_perk(Cheats::perk_name(i)));
        }
    }
    if (lobby_row("Remove All Perks", true, !supported)) {
        action(cheats_.remove_perks());
    }

    ImGui::PushFont(overlay::fonts().small);
    ImGui::Indent(kFormPad * s);
    ImGui::Spacing();
    if (!supported) {
        note("Perk editing needs the verified player/client state for this build "
             "(see docs/offset-research.md).", true);
    } else {
        note("Perks are written directly into the engine perk bits for your player "
             "(Juggernog also sets max health to 160, Deadshot sets its client "
             "flag); Double Tap, Speed Cola, Stamin-Up, PhD Flopper, Mule Kick and "
             "Deadshot effects are picked up live. The script-driven HUD perk icons "
             "and solo Quick Revive lives are not created by this path.");
    }
    ImGui::Unindent(kFormPad * s);
    ImGui::PopFont();
}

/* ------------------------------------------------------------------------- */
/* Teleport tab                                                              */
/* ------------------------------------------------------------------------- */

void ModMenu::draw_teleport_tab()
{
    const float s = ui_scale();
    const bool supported = cheats_.position_supported();

    if (cheats_.teleport_slot < 0 || cheats_.teleport_slot > 2) {
        cheats_.teleport_slot = 0;
    }
    for (int i = 0; i < 3; ++i) {
        char label[32];
        snprintf(label, sizeof(label), "Slot %d", i + 1);
        if (lobby_row(label, true, false, cheats_.teleport_slot == i)) {
            cheats_.teleport_slot = i;
        }
    }
    const int slot = cheats_.teleport_slot;
    char save_label[64];
    char tp_label[64];
    snprintf(save_label, sizeof(save_label), "Save Current Position (Slot %d)", slot + 1);
    snprintf(tp_label, sizeof(tp_label), "Teleport To Slot %d", slot + 1);
    if (lobby_row(save_label, true, !supported)) {
        action(cheats_.save_position(slot));
    }
    if (lobby_row(tp_label, true, !supported)) {
        action(cheats_.teleport_to_slot(slot));
    }
    if (lobby_row("Teleport To Nearest Zombie", true, !supported)) {
        action(cheats_.teleport_to_zombie());
    }
    if (lobby_row("Group Zombies Around Me", true, !supported)) {
        action(cheats_.group_zombies());
    }

    ImGui::PushFont(overlay::fonts().small);
    ImGui::Indent(kFormPad * s);
    ImGui::Spacing();
    if (cheats_.teleport_saved[slot]) {
        ImGui::Text("Saved slot %d: %.1f, %.1f, %.1f", slot + 1,
                    cheats_.teleport_pos[slot][0], cheats_.teleport_pos[slot][1],
                    cheats_.teleport_pos[slot][2]);
    } else {
        ImGui::TextDisabled("Slot %d is empty", slot + 1);
    }
    if (!supported) {
        note("Save/teleport needs a verified local-player position offset for this build. "
             "Slot memory still works for testing the UI.", true);
    }
    ImGui::TextDisabled("Manual coordinates");
    ImGui::BeginDisabled(!supported);
    ImGui::SetNextItemWidth(150.0f * s);
    ImGui::InputFloat("X", &teleport_manual_[0], 10.0f, 100.0f, "%.1f");
    ImGui::SetNextItemWidth(150.0f * s);
    ImGui::InputFloat("Y", &teleport_manual_[1], 10.0f, 100.0f, "%.1f");
    ImGui::SetNextItemWidth(150.0f * s);
    ImGui::InputFloat("Z", &teleport_manual_[2], 10.0f, 100.0f, "%.1f");
    if (ImGui::Button("Apply Coordinates", ImVec2(form_avail(), 0.0f))) {
        bool ok = bridge_.write_position(teleport_manual_);
        notify(ok ? "Teleported to manual coordinates" : "Could not write position", !ok);
    }
    ImGui::EndDisabled();
    note("Tip: save a slot on solid ground before testing teleport; writing bad coordinates "
         "can drop you out of the map.");
    ImGui::Unindent(kFormPad * s);
    ImGui::PopFont();
}

/* ------------------------------------------------------------------------- */
/* Camera tab                                                                */
/* ------------------------------------------------------------------------- */

void ModMenu::draw_camera_tab()
{
    const float s = ui_scale();
    if (lobby_row(cfg_.camera_third_person ? "Third Person Camera (ON)"
                                           : "Third Person Camera (OFF)")) {
        cfg_.camera_third_person = !cfg_.camera_third_person;
        config_save_camera(cfg_);
    }

    ImGui::PushFont(overlay::fonts().small);
    ImGui::Indent(kFormPad * s);
    ImGui::Spacing();
    note("Camera dvars applied live by the DvarTunables module: cg_fov, "
         "cg_thirdPerson and cg_thirdPersonRange. Reset here returns them to "
         "the engine defaults (FOV 65, third person off, range 120).");
    ImGui::TextUnformatted("Field of view (cg_fov, default 65)");
    float fov = (float)cfg_.camera_fov;
    ImGui::SetNextItemWidth(form_avail());
    if (ImGui::SliderFloat("##camera_fov", &fov, 55.0f, 120.0f, "%.0f deg")) {
        cfg_.camera_fov = fov;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        config_save_camera(cfg_);
    }
    ImGui::TextUnformatted("Third-person range");
    float range = (float)cfg_.camera_third_person_range;
    ImGui::SetNextItemWidth(form_avail());
    if (ImGui::SliderFloat("##camera_tp_range", &range, 60.0f, 300.0f, "%.0f")) {
        cfg_.camera_third_person_range = range;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        config_save_camera(cfg_);
    }
    ImGui::Unindent(kFormPad * s);
    ImGui::PopFont();
}

/* ------------------------------------------------------------------------- */
/* Aimbot tab                                                                */
/* ------------------------------------------------------------------------- */

void ModMenu::draw_aimbot_tab()
{
    const float s = ui_scale();
    if (lobby_row(cfg_.aimbot_enabled ? "Enable Aimbot (ON)" : "Enable Aimbot (OFF)")) {
        cfg_.aimbot_enabled = !cfg_.aimbot_enabled;
        config_save_vision(cfg_);
    }
    if (lobby_row(cfg_.aimbot_ads_only ? "Aim Mode: ADS Only (LT / RMB)"
                                       : "Aim Mode: Always On")) {
        cfg_.aimbot_ads_only = !cfg_.aimbot_ads_only;
        config_save_vision(cfg_);
    }
    if (lobby_row(cfg_.aimbot_head ? "Target Bone: Head" : "Target Bone: Chest")) {
        cfg_.aimbot_head = !cfg_.aimbot_head;
        config_save_vision(cfg_);
    }
    {
        static const char *const kPriority[] = { "Crosshair", "Nearest", "Lowest Health" };
        int mode = cfg_.aimbot_target_mode;
        if (mode < 0 || mode > 2) {
            mode = 0;
        }
        char label[64];
        snprintf(label, sizeof(label), "Target Priority: %s", kPriority[mode]);
        if (lobby_row(label)) {
            cfg_.aimbot_target_mode = (mode + 1) % 3;
            config_save_vision(cfg_);
        }
    }
    if (lobby_row(cfg_.triggerbot_enabled ? "Triggerbot (ON)" : "Triggerbot (OFF)")) {
        cfg_.triggerbot_enabled = !cfg_.triggerbot_enabled;
        config_save_vision(cfg_);
    }

    ImGui::PushFont(overlay::fonts().small);
    ImGui::Indent(kFormPad * s);
    ImGui::Spacing();
    note("Tracks the chosen zombie inside the FOV cone (priority: angle to the "
         "crosshair, nearest distance or lowest health) and smoothly steers the "
         "camera at the selected bone. Triggerbot taps fire when your crosshair "
         "rests on a zombie. Solo/offline only.");
    ImGui::TextUnformatted("Aim FOV (half-angle)");
    float fov = (float)cfg_.aimbot_fov;
    ImGui::SetNextItemWidth(form_avail());
    if (ImGui::SliderFloat("##aimbot_fov", &fov, 2.0f, 90.0f, "%.0f deg")) {
        cfg_.aimbot_fov = fov;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        config_save_vision(cfg_);
    }
    ImGui::TextUnformatted("Max distance");
    float max_m = (float)cfg_.aimbot_max_distance * 0.0254f;
    ImGui::SetNextItemWidth(form_avail());
    if (ImGui::SliderFloat("##aimbot_dist", &max_m, 1.5f, 75.0f, "%.0f m")) {
        cfg_.aimbot_max_distance = max_m / 0.0254f;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        config_save_vision(cfg_);
    }
    ImGui::TextUnformatted("Smoothing (1.00 = instant)");
    float smooth = (float)cfg_.aimbot_smoothing;
    ImGui::SetNextItemWidth(form_avail());
    if (ImGui::SliderFloat("##aimbot_smooth", &smooth, 0.02f, 1.0f, "%.2f")) {
        cfg_.aimbot_smoothing = smooth;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        config_save_vision(cfg_);
    }
    ImGui::TextUnformatted("Lead prediction (target velocity)");
    float lead = (float)cfg_.aimbot_lead_ms;
    ImGui::SetNextItemWidth(form_avail());
    if (ImGui::SliderFloat("##aimbot_lead", &lead, 0.0f, 250.0f, "%.0f ms")) {
        cfg_.aimbot_lead_ms = lead;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        config_save_vision(cfg_);
    }
    ImGui::TextUnformatted("Humanisation jitter (0.00 = off)");
    float jitter = (float)cfg_.aimbot_jitter;
    ImGui::SetNextItemWidth(form_avail());
    if (ImGui::SliderFloat("##aimbot_jitter", &jitter, 0.0f, 5.0f, "%.2f deg")) {
        cfg_.aimbot_jitter = jitter;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        config_save_vision(cfg_);
    }
    ImGui::TextUnformatted("Triggerbot delay");
    int trig_delay = cfg_.triggerbot_delay_ms;
    ImGui::SetNextItemWidth(form_avail());
    if (ImGui::SliderInt("##trigger_delay", &trig_delay, 0, 300, "%d ms")) {
        cfg_.triggerbot_delay_ms = trig_delay;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        config_save_vision(cfg_);
    }
    ImGui::TextUnformatted("Triggerbot chance");
    int trig_chance = cfg_.triggerbot_chance;
    ImGui::SetNextItemWidth(form_avail());
    if (ImGui::SliderInt("##trigger_chance", &trig_chance, 1, 100, "%d%%")) {
        cfg_.triggerbot_chance = trig_chance;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        config_save_vision(cfg_);
    }
    ImGui::TextUnformatted("Triggerbot burst shots");
    int trig_burst = cfg_.triggerbot_burst;
    ImGui::SetNextItemWidth(form_avail());
    if (ImGui::SliderInt("##trigger_burst", &trig_burst, 1, 10, "%d shots")) {
        cfg_.triggerbot_burst = trig_burst;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        config_save_vision(cfg_);
    }
    ImGui::TextUnformatted("Triggerbot burst gap");
    int trig_gap = cfg_.triggerbot_burst_gap_ms;
    ImGui::SetNextItemWidth(form_avail());
    if (ImGui::SliderInt("##trigger_gap", &trig_gap, 40, 500, "%d ms")) {
        cfg_.triggerbot_burst_gap_ms = trig_gap;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        config_save_vision(cfg_);
    }
    if (aimbot_ != nullptr) {
        ImGui::TextDisabled("Status: %s", aimbot_->status_text());
    } else {
        ImGui::TextDisabled("Status: aimbot module not attached");
    }
    ImGui::Unindent(kFormPad * s);
    ImGui::PopFont();
}

/* ------------------------------------------------------------------------- */
/* ESP tab                                                                   */
/* ------------------------------------------------------------------------- */

void ModMenu::draw_esp_tab()
{
    const float s = ui_scale();
    if (lobby_row(cfg_.esp_enabled ? "Enable ESP (ON)" : "Enable ESP (OFF)")) {
        cfg_.esp_enabled = !cfg_.esp_enabled;
        config_save_vision(cfg_);
    }
    if (lobby_row(cfg_.esp_boxes ? "Boxes: ON" : "Boxes: OFF")) {
        cfg_.esp_boxes = !cfg_.esp_boxes;
        config_save_vision(cfg_);
    }
    if (lobby_row(cfg_.esp_health ? "Health Text: ON" : "Health Text: OFF")) {
        cfg_.esp_health = !cfg_.esp_health;
        config_save_vision(cfg_);
    }
    if (lobby_row(cfg_.esp_health_bars ? "Health Bars: ON" : "Health Bars: OFF")) {
        cfg_.esp_health_bars = !cfg_.esp_health_bars;
        config_save_vision(cfg_);
    }
    if (lobby_row(cfg_.esp_names ? "Names: ON" : "Names: OFF")) {
        cfg_.esp_names = !cfg_.esp_names;
        config_save_vision(cfg_);
    }
    if (lobby_row(cfg_.esp_distance ? "Distance Text: ON" : "Distance Text: OFF")) {
        cfg_.esp_distance = !cfg_.esp_distance;
        config_save_vision(cfg_);
    }
    if (lobby_row(cfg_.esp_snaplines ? "Snaplines: ON" : "Snaplines: OFF")) {
        cfg_.esp_snaplines = !cfg_.esp_snaplines;
        config_save_vision(cfg_);
    }
    if (lobby_row(cfg_.esp_radar ? "Radar: ON" : "Radar: OFF")) {
        cfg_.esp_radar = !cfg_.esp_radar;
        config_save_vision(cfg_);
    }
    if (lobby_row(cfg_.esp_crosshair ? "Custom Crosshair: ON" : "Custom Crosshair: OFF")) {
        cfg_.esp_crosshair = !cfg_.esp_crosshair;
        config_save_vision(cfg_);
    }
    if (lobby_row(cfg_.esp_fov_circle ? "Aimbot FOV Circle: ON" : "Aimbot FOV Circle: OFF")) {
        cfg_.esp_fov_circle = !cfg_.esp_fov_circle;
        config_save_vision(cfg_);
    }
    if (lobby_row(cfg_.esp_fullbright ? "Fullbright: ON" : "Fullbright: OFF")) {
        cfg_.esp_fullbright = !cfg_.esp_fullbright;
        config_save_vision(cfg_);
    }
    if (lobby_row(cfg_.esp_nofog ? "Disable Fog: ON" : "Disable Fog: OFF")) {
        cfg_.esp_nofog = !cfg_.esp_nofog;
        config_save_vision(cfg_);
    }
    if (lobby_row(cfg_.chams_enabled ? "Chams (Experimental): ON" : "Chams (Experimental): OFF")) {
        cfg_.chams_enabled = !cfg_.chams_enabled;
        config_save_chams(cfg_);
    }
    {
        char label[64];
        int ci = cfg_.chams_color;
        if (ci < 0 || ci >= chams::color_count()) {
            ci = 0;
        }
        snprintf(label, sizeof(label), "Chams Color: %s", chams::color_name(ci));
        if (lobby_row(label)) {
            cfg_.chams_color = (ci + 1) % chams::color_count();
            config_save_chams(cfg_);
        }
    }
    if (lobby_row(cfg_.chams_through_walls ? "Chams Through Walls: ON"
                                           : "Chams Through Walls: OFF")) {
        cfg_.chams_through_walls = !cfg_.chams_through_walls;
        config_save_chams(cfg_);
    }

    ImGui::PushFont(overlay::fonts().small);
    ImGui::Indent(kFormPad * s);
    ImGui::Spacing();
    note("Draws red target boxes, names, health text + bars, distance, optional "
         "snaplines, a top-right radar of nearby zombies, an optional custom "
         "crosshair and the aimbot FOV ring. Works while playing and with the "
         "lobby open. Chams recolours learned character models through the "
         "D3D9 draw hook (independent of ESP).");
    ImGui::TextUnformatted("Max ESP distance");
    float esp_m = (float)cfg_.esp_max_distance * 0.0254f;
    ImGui::SetNextItemWidth(form_avail());
    if (ImGui::SliderFloat("##esp_dist", &esp_m, 4.0f, 100.0f, "%.0f m")) {
        cfg_.esp_max_distance = esp_m / 0.0254f;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        config_save_vision(cfg_);
    }
    ImGui::Unindent(kFormPad * s);
    ImGui::PopFont();
}

/* ------------------------------------------------------------------------- */
/* Hotkeys tab                                                               */
/* ------------------------------------------------------------------------- */

void ModMenu::draw_hotkeys_tab()
{
    const float s = ui_scale();
    if (lobby_row("Reset All Hotkeys To Defaults")) {
        hotkeys_.reset_all();
        notify("All hotkeys reset to defaults", false);
    }
    ImGui::Spacing();

    ImGui::PushFont(overlay::fonts().small);
    ImGui::Indent(kFormPad * s);
    ImGui::SetNextItemWidth(form_avail());
    ImGui::InputTextWithHint("##hotkey_filter", "Filter actions...", &hotkey_filter_);
    if (hotkeys_.capturing()) {
        if (ImGui::Button("Cancel Capture (Esc)", ImVec2(form_avail(), 0.0f))) {
            hotkeys_.cancel_capture();
        }
        note("Press the new key combination now; Esc cancels.", true);
    }

    /* Detect duplicate bindings so conflicts are visible at a glance. */
    auto conflict_count = [&](int action_index) -> int {
        const std::string &binding = hotkeys_.binding((ZmActionId)action_index);
        int count = 0;
        for (int j = 0; j < ZM_ACTION_COUNT; ++j) {
            if (hotkeys_.binding((ZmActionId)j) == binding) {
                ++count;
            }
        }
        return count;
    };

    const float table_w = form_avail();
    if (ImGui::BeginTable("##hotkeys_table", 3,
                          ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH |
                              ImGuiTableFlags_SizingStretchProp,
                          ImVec2(table_w, 0.0f))) {
        ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Binding", ImGuiTableColumnFlags_WidthFixed, 112.0f * s);
        ImGui::TableSetupColumn("Reset", ImGuiTableColumnFlags_WidthFixed, 54.0f * s);
        ImGui::TableHeadersRow();

        for (int i = 0; i < ZM_HOTKEY_DEFAULT_COUNT; ++i) {
            const ZmHotkeyDefault &def = ZM_HOTKEY_DEFAULTS[i];
            std::string searchable = std::string(def.label) + " " + def.description + " " +
                                     def.config_key;
            if (!contains_ci(searchable, hotkey_filter_)) {
                continue;
            }
            ImGui::PushID(i);
            ImGui::TableNextRow();

            ImGui::TableSetColumnIndex(0);
            ImGui::AlignTextToFramePadding();
            ImGui::TextWrapped("%s", def.label);
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.56f, 0.58f, 0.60f, 1.0f));
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextWrapped("%s", def.description);
            ImGui::PopTextWrapPos();
            ImGui::PopStyleColor();

            ImGui::TableSetColumnIndex(1);
            bool capturing_this = hotkeys_.capturing() &&
                                  hotkeys_.capture_action() == def.id;
            std::string binding = hotkeys_.binding(def.id);
            if (capturing_this) {
                binding = "Press a key...";
            } else if (conflict_count(i) > 1) {
                binding += " (!)";
            }
            if (ImGui::Button(binding.c_str(), ImVec2(-1.0f, 0.0f))) {
                hotkeys_.begin_capture(def.id);
                notify(std::string("Capturing hotkey for ") + def.label +
                           " - press a key combo, Esc cancels", false);
            }
            if (ImGui::IsItemHovered()) {
                if (capturing_this) {
                    ImGui::SetTooltip("Press the new key combination. Escape cancels.");
                } else if (conflict_count(i) > 1) {
                    ImGui::SetTooltip("Conflict: this key is also bound to another action.");
                } else {
                    ImGui::SetTooltip("Click, then press the new key combination.");
                }
            }

            ImGui::TableSetColumnIndex(2);
            if (ImGui::Button("Reset", ImVec2(-1.0f, 0.0f))) {
                hotkeys_.set_binding(def.id, "");
                notify(std::string("Reset ") + def.label + " to " + def.default_key, false);
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    note("Syntax: single keys (+, 1, F1, Home, letters), modifiers (Ctrl+, Alt+, "
         "Shift+) and Mouse3/Mouse4/Mouse5. Bindings save immediately to config.ini.");
    ImGui::Unindent(kFormPad * s);
    ImGui::PopFont();
}

/* ------------------------------------------------------------------------- */
/* Settings tab                                                              */
/* ------------------------------------------------------------------------- */

void ModMenu::draw_settings_tab()
{
    const float s = ui_scale();
    ImGui::PushFont(overlay::fonts().small);
    ImGui::Indent(kFormPad * s);
    ImGui::Spacing();

    ImGui::TextDisabled("APPEARANCE");
    ImGui::TextUnformatted("Overlay scale");
    float scale = (float)cfg_.overlay_scale;
    ImGui::SetNextItemWidth(form_avail());
    if (ImGui::SliderFloat("##overlay_scale", &scale, 0.75f, 1.75f, "%.2fx")) {
        cfg_.overlay_scale = scale;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        config_save_overlay(cfg_);
        mod_menu_apply_style(cfg_);
    }

    ImGui::TextUnformatted("Overlay opacity");
    float opacity_pct = (float)cfg_.overlay_opacity * 100.0f;
    ImGui::SetNextItemWidth(form_avail());
    if (ImGui::SliderFloat("##overlay_opacity", &opacity_pct, 50.0f, 100.0f, "%.0f%%")) {
        cfg_.overlay_opacity = opacity_pct / 100.0f;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        config_save_overlay(cfg_);
        mod_menu_apply_style(cfg_);
    }

    bool show_fps = cfg_.show_fps;
    if (ImGui::Checkbox("Show FPS counter", &show_fps)) {
        cfg_.show_fps = show_fps;
        config_save_overlay(cfg_);
    }

    ImGui::TextUnformatted("Accent theme");
    const ThemeDef *current_theme = &theme_for(cfg_.theme);
    ImGui::SetNextItemWidth(form_avail());
    if (ImGui::BeginCombo("##accent_theme", current_theme->label)) {
        for (const ThemeDef &t : kThemes) {
            bool selected = (cfg_.theme == t.id);
            if (ImGui::Selectable(t.label, selected)) {
                cfg_.theme = t.id;
                config_save_overlay(cfg_);
                mod_menu_apply_style(cfg_);
            }
            if (selected) {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
    }

    ImGui::Spacing();
    ImGui::TextDisabled("CONSOLE BRIDGE");
    note(console_ready()
             ? "Status: enabled (synthetic console input, sv_cheats 1 auto-issued)."
             : "Status: disabled (enable Developer console in the launcher and relaunch).",
         !console_ready());
    ImGui::SetNextItemWidth(form_avail());
    ImGui::InputTextWithHint("##console_input", "Quick console command (e.g. notarget)",
                             &cheats_.console_input);
    ImGui::BeginDisabled(!console_ready() || cheats_.console_input.empty());
    if (ImGui::Button("Run Console Command", ImVec2(form_avail(), 0.0f))) {
        action(cheats_.console_command(cheats_.console_input));
    }
    ImGui::EndDisabled();

    ImGui::Spacing();
    ImGui::TextDisabled("CONFIGURATION");
    ImGui::TextWrapped("Config: %s", cfg_.path.c_str());
    ImGui::TextWrapped("Overlay log: %s", zm_log::path().c_str());
    if (ImGui::Button("Reload config.ini", ImVec2(form_avail(), 0.0f))) {
        if (config_load(cfg_)) {
            hotkeys_.reload();
            mod_menu_apply_style(cfg_);
            notify("Reloaded config.ini", false);
        } else {
            notify("config.ini not found; defaults kept", true);
        }
    }
    if (ImGui::Button("Save Overlay Settings", ImVec2(form_avail(), 0.0f))) {
        bool ok = config_save_overlay(cfg_);
        notify(ok ? "Overlay settings saved to config.ini" : "Could not save config.ini", !ok);
    }
    if (ImGui::Button("Reset Hotkeys", ImVec2(form_avail(), 0.0f))) {
        hotkeys_.reset_all();
        notify("All hotkeys reset to defaults", false);
    }

    ImGui::Spacing();
    ImGui::TextDisabled("SCOPE");
    note("Solo/offline modded-lobby menu. No network, Steam, or anti-cheat interaction. "
         "Gameplay memory cheats only run when a verified pointer path exists for this "
         "BlackOps.exe build; otherwise they report unavailable (see docs/offset-research.md).");
    ImGui::Unindent(kFormPad * s);
    ImGui::PopFont();
}

/* ------------------------------------------------------------------------- */
/* Toast notifications                                                       */
/* ------------------------------------------------------------------------- */

void ModMenu::draw_toasts()
{
    if (toasts_.empty()) {
        return;
    }
    double now = ImGui::GetTime();
    while (!toasts_.empty() && toasts_.front().expire_at <= now) {
        toasts_.pop_front();
    }
    if (toasts_.empty()) {
        return;
    }
    ImGuiIO &io = ImGui::GetIO();
    const float s = ui_scale();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 18.0f * s, io.DisplaySize.y - 18.0f * s),
                            ImGuiCond_Always, ImVec2(1.0f, 1.0f));
    ImGui::SetNextWindowBgAlpha(0.92f);
    const float rounding = is_classic_lobby(cfg_) ? 0.0f : 10.0f * s;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, rounding);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f * s, 10.0f * s));
    ImGui::PushFont(overlay::fonts().small);
    if (ImGui::Begin("##zm_toasts", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                         ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoNav |
                         ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_NoFocusOnAppearing)) {
        ImGui::PushTextWrapPos(340.0f * s);
        for (size_t i = 0; i < toasts_.size(); ++i) {
            const Toast &t = toasts_[i];
            if (t.error) {
                ImGui::TextColored(ImVec4(1.0f, 0.56f, 0.48f, 1.0f), "!  %s", t.message.c_str());
            } else {
                ImGui::TextColored(ImVec4(0.68f, 1.0f, 0.55f, 1.0f), "[OK]  %s", t.message.c_str());
            }
        }
        ImGui::PopTextWrapPos();
    }
    ImGui::End();
    ImGui::PopFont();
    ImGui::PopStyleVar(2);
}
