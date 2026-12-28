/*
 * mod_menu.cpp - Dear ImGui modded-lobby menu for Black Ops Zombies.
 */
#include "mod_menu.hpp"

#include <windows.h>
#include <xinput.h>

#include "imgui.h"
#include "imgui_stdlib.h"
#include "log.hpp"
#include "zm_actions.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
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
      ImVec4(0.98f, 0.25f, 0.24f, 1.00f), ImVec4(1.00f, 0.45f, 0.42f, 1.00f),
      ImVec4(0.24f, 0.07f, 0.07f, 1.00f) },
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

constexpr int kTabCount = 8;
const char *const kCategoryNames[kTabCount] = {
    "PLAYER", "WEAPONS", "ZOMBIES", "ROUND", "PERKS", "TELEPORT", "HOTKEYS", "SETTINGS"
};
const char *const kMainItems[kTabCount] = {
    "Player Menu", "Weapons Menu", "Zombies Menu", "Round Menu",
    "Perk Menu", "Teleport Menu", "Hotkeys", "Settings"
};

} /* namespace */

void mod_menu_apply_style(const ZMConfig &cfg)
{
    ImGuiStyle &style = ImGui::GetStyle();
    style = ImGuiStyle();
    const ThemeDef &theme = theme_for(cfg.theme);

    style.WindowPadding = ImVec2(14.0f, 12.0f);
    style.FramePadding = ImVec2(10.0f, 5.0f);
    style.ItemSpacing = ImVec2(8.0f, 6.0f);
    style.ItemInnerSpacing = ImVec2(8.0f, 5.0f);
    style.CellPadding = ImVec2(8.0f, 5.0f);
    style.ScrollbarSize = 12.0f;
    style.GrabMinSize = 12.0f;
    style.WindowRounding = 4.0f;
    style.ChildRounding = 3.0f;
    style.FrameRounding = 4.0f;
    style.PopupRounding = 4.0f;
    style.ScrollbarRounding = 4.0f;
    style.GrabRounding = 3.0f;
    style.TabRounding = 4.0f;
    style.WindowBorderSize = 1.0f;
    style.ChildBorderSize = 1.0f;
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

    /* EnCoReV8-style classic lobby palette: translucent dark gray panel,
     * red header/selection bars, white text. */
    if (cfg.theme == "reddot") {
        c[ImGuiCol_WindowBg] = ImVec4(0.20f, 0.20f, 0.22f, cfg.overlay_opacity);
        c[ImGuiCol_ChildBg] = ImVec4(0.13f, 0.13f, 0.15f, 0.65f);
        c[ImGuiCol_PopupBg] = ImVec4(0.12f, 0.12f, 0.13f, 0.97f);
        c[ImGuiCol_Border] = ImVec4(0.23f, 0.23f, 0.25f, 1.00f);
        c[ImGuiCol_Button] = ImVec4(0.19f, 0.19f, 0.21f, 1.00f);
        c[ImGuiCol_ButtonHovered] = ImVec4(0.45f, 0.08f, 0.09f, 1.00f);
        c[ImGuiCol_ButtonActive] = ImVec4(0.62f, 0.08f, 0.09f, 1.00f);
        c[ImGuiCol_FrameBg] = ImVec4(0.17f, 0.17f, 0.19f, 1.00f);
        c[ImGuiCol_FrameBgHovered] = ImVec4(0.26f, 0.10f, 0.11f, 1.00f);
        c[ImGuiCol_FrameBgActive] = ImVec4(0.36f, 0.10f, 0.11f, 1.00f);
        c[ImGuiCol_Header] = ImVec4(0.72f, 0.05f, 0.06f, 1.00f);
        c[ImGuiCol_HeaderHovered] = ImVec4(0.80f, 0.08f, 0.08f, 1.00f);
        c[ImGuiCol_HeaderActive] = ImVec4(0.65f, 0.04f, 0.05f, 1.00f);
        c[ImGuiCol_TextSelectedBg] = ImVec4(0.72f, 0.05f, 0.06f, 0.45f);
    }

    style.ScaleAllSizes(cfg.overlay_scale);
    ImGuiIO &io = ImGui::GetIO();
    io.FontGlobalScale = cfg.overlay_scale;
}

ModMenu::ModMenu(Cheats &cheats, HotkeyManager &hotkeys, ZMConfig &cfg, GameBridge &bridge)
    : cheats_(cheats), hotkeys_(hotkeys), cfg_(cfg), bridge_(bridge)
{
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

void ModMenu::section(const char *title)
{
    ImGui::Spacing();
    ImGui::TextColored(theme_for(cfg_.theme).accent, "[ %s ]", title);
    ImGui::Separator();
}

void ModMenu::unsupported_note(const char *text)
{
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.74f, 0.40f, 1.0f));
    ImGui::TextWrapped("%s", text);
    ImGui::PopStyleColor();
}

void ModMenu::on_menu_opened()
{
    menu_needs_focus_ = true;
    prev_gamepad_buttons_ = 0;
    controller_seen_ = false;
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
        }
        if (pressed & XINPUT_GAMEPAD_B) {
            show_menu = false;
            ZM_LOG_INFO("Controller B pressed: closing mod lobby");
        }
    } else {
        /* Submenu: B goes back to the lobby list; LB/RB cycle categories. */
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
    const float scale = cfg_.overlay_scale;
    const float width = ImGui::GetContentRegionAvail().x;
    const float height = 32.0f * scale;
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList *dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + width, p.y + height), IM_COL32(184, 12, 15, 255));
    ImVec2 text_size = ImGui::CalcTextSize(title);
    dl->AddText(ImVec2(p.x + (width - text_size.x) * 0.5f,
                       p.y + (height - text_size.y) * 0.5f),
                IM_COL32(255, 255, 255, 255), title);
    ImGui::Dummy(ImVec2(width, height));
}

void ModMenu::draw_main_menu(bool &show_menu)
{
    const float scale = cfg_.overlay_scale;
    draw_lobby_header("ZOMBIES MANAGER v" ZM_VERSION);
    ImGui::Spacing();

    if (!hotkeys_.capturing()) {
        if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) {
            main_selected_ = (main_selected_ + kTabCount - 1) % kTabCount;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) {
            main_selected_ = (main_selected_ + 1) % kTabCount;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)) {
            selected_tab_ = main_selected_;
            return;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            show_menu = false;
            return;
        }
    }

    const float row_h = 25.0f * scale;
    const float row_w = ImGui::GetContentRegionAvail().x;
    ImDrawList *dl = ImGui::GetWindowDrawList();
    for (int i = 0; i < kTabCount; ++i) {
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("##lobby_item", ImVec2(row_w, row_h))) {
            main_selected_ = i;
            selected_tab_ = i;
        }
        if (ImGui::IsItemHovered()) {
            main_selected_ = i;
        }
        ImGui::PopID();

        const bool selected = (i == main_selected_);
        if (selected) {
            dl->AddRectFilled(p, ImVec2(p.x + row_w, p.y + row_h),
                              IM_COL32(184, 12, 15, 255));
        }
        const char *label = kMainItems[i];
        ImVec2 ts = ImGui::CalcTextSize(label);
        dl->AddText(ImVec2(p.x + (row_w - ts.x) * 0.5f, p.y + (row_h - ts.y) * 0.5f),
                    selected ? IM_COL32(255, 255, 255, 255) : IM_COL32(205, 205, 205, 255),
                    label);
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::TextDisabled("D-Pad Navigate   A Select   B Close");
    ImGui::TextDisabled("ADS + Knife: Open / Close");
}

void ModMenu::draw_submenu(bool &show_menu)
{
    (void)show_menu;
    const float scale = cfg_.overlay_scale;
    if (selected_tab_ < 0 || selected_tab_ >= kTabCount) {
        selected_tab_ = -1;
        return;
    }
    char header_title[64];
    snprintf(header_title, sizeof(header_title), "%s MENU", kCategoryNames[selected_tab_]);
    draw_lobby_header(header_title);
    ImGui::Spacing();

    if (ImGui::SmallButton("[ < BACK ]")) {
        selected_tab_ = -1;
        return;
    }
    ImGui::SameLine();
    ImGui::TextDisabled("B / Esc: Back");

    if (hotkeys_.capturing()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.72f, 0.35f, 1.0f));
        ImGui::TextWrapped("Capturing hotkey for '%s' - press a key combination, or Esc to cancel.",
                           zm_hotkey_config_key((ZmActionId)hotkeys_.capture_action()));
        ImGui::PopStyleColor();
    }

    const float footer_h = 20.0f * scale;
    float body_h = ImGui::GetContentRegionAvail().y - footer_h;
    if (body_h < 80.0f) {
        body_h = 80.0f;
    }
    if (ImGui::BeginChild("##sub_body", ImVec2(0.0f, body_h),
                          ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground)) {
        switch (selected_tab_) {
        case 0: draw_player_tab(); break;
        case 1: draw_weapons_tab(); break;
        case 2: draw_zombies_tab(); break;
        case 3: draw_round_tab(); break;
        case 4: draw_perks_tab(); break;
        case 5: draw_teleport_tab(); break;
        case 6: draw_hotkeys_tab(); break;
        case 7: draw_settings_tab(); break;
        default: break;
        }
    }
    ImGui::EndChild();

    ImGui::Separator();
    ImGui::TextDisabled("ADS + Knife: Open/Close  |  LB/RB: Change category");
}

void ModMenu::draw(bool &show_menu)
{
    ImGuiIO &io = ImGui::GetIO();

    /* Controller navigation of the lobby/submenus. */
    poll_controller(show_menu);
    if (selected_tab_ >= kTabCount) {
        selected_tab_ = -1;
    }
    if (selected_tab_ >= 0 && !hotkeys_.capturing() &&
        ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        selected_tab_ = -1;
    }

    /* Live opacity update for the main window background. */
    ImGui::GetStyle().Colors[ImGuiCol_WindowBg].w = cfg_.overlay_opacity;

    const float scale = cfg_.overlay_scale;
    const float desired_w = 400.0f * scale;
    const float max_w = io.DisplaySize.x * 0.42f;
    const float win_w = desired_w < max_w ? desired_w : max_w;
    const float main_h = 24.0f * scale + 32.0f * scale + 12.0f * scale +
                         (float)kTabCount * 25.0f * scale + 70.0f * scale;
    const float win_h = (selected_tab_ < 0) ? main_h : io.DisplaySize.y * 0.82f;

    ImGui::SetNextWindowSize(ImVec2(win_w, win_h), ImGuiCond_Always);
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 8.0f * scale, io.DisplaySize.y * 0.06f),
                            ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    if (menu_needs_focus_) {
        ImGui::SetNextWindowFocus();
        menu_needs_focus_ = false;
    }

    bool open = true;
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
                             ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize;
    if (selected_tab_ < 0) {
        flags |= ImGuiWindowFlags_NoScrollbar;
    }
    if (ImGui::Begin("##zombies_lobby", &open, flags)) {
        if (selected_tab_ < 0) {
            draw_main_menu(show_menu);
        } else {
            draw_submenu(show_menu);
        }
    }
    ImGui::End();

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
    const ThemeDef &theme = theme_for(cfg_.theme);
    section("SURVIVABILITY");
    if (!console_ready()) {
        unsupported_note("Console bridge is disabled. Enable 'Developer console' in the launcher "
                         "and relaunch to use god mode / noclip.");
    }
    ImGui::BeginDisabled(!console_ready());
    if (ImGui::Button(cheats_.god_on ? "God mode: ON  (F1)" : "God mode: OFF  (F1)", ImVec2(240, 0))) {
        action(cheats_.toggle_god());
    }
    ImGui::SameLine();
    if (ImGui::Button(cheats_.noclip_on ? "Noclip: ON  (F2)" : "Noclip: OFF  (F2)", ImVec2(240, 0))) {
        action(cheats_.toggle_noclip());
    }
    ImGui::EndDisabled();
    ImGui::TextDisabled("God mode and noclip are submitted to the engine console via Cbuf_AddText (sv_cheats 1 is issued first).");

    section("POINTS");
    if (cheats_.points_supported()) {
        int current = 0;
        ActionResult r = cheats_.read_points(current);
        if (r.ok) {
            ImGui::TextColored(theme.accent, "Current points: %d", current);
        } else {
            ImGui::TextDisabled("Current points: not resolvable right now");
        }
    } else {
        unsupported_note("Points editing requires a verified local-player pointer path for this "
                         "build. See docs/offset-research.md (no offsets are guessed).");
    }
    ImGui::BeginDisabled(!cheats_.points_supported());
    ImGui::SetNextItemWidth(180);
    ImGui::InputInt("Points value", &cheats_.points_input, 100, 1000);
    if (ImGui::Button("+500"))  { action(cheats_.add_points(500)); }
    ImGui::SameLine();
    if (ImGui::Button("+1000")) { action(cheats_.add_points(1000)); }
    ImGui::SameLine();
    if (ImGui::Button("+5000")) { action(cheats_.add_points(5000)); }
    ImGui::SameLine();
    if (ImGui::Button("+10000")) { action(cheats_.add_points(10000)); }
    ImGui::SameLine();
    if (ImGui::Button("Set points")) { action(cheats_.set_points(cheats_.points_input)); }
    ImGui::EndDisabled();

    section("STATUS");
    ImGui::TextDisabled("Build profile: %s  ·  Console: %s  ·  Player offsets: %s",
                        "v" ZM_VERSION,
                        console_ready() ? "ready" : "disabled",
                        cheats_.points_supported() ? "verified" : "not verified");
}

/* ------------------------------------------------------------------------- */
/* Weapons tab                                                               */
/* ------------------------------------------------------------------------- */

void ModMenu::draw_weapons_tab()
{
    section("GIVE WEAPON (CONSOLE)");
    if (!console_ready()) {
        unsupported_note("Console bridge is disabled. Enable 'Developer console' in the launcher and relaunch.");
    }
    ImGui::BeginDisabled(!console_ready());

    int weapon_count = 0;
    const WeaponOption *weapon_list = Cheats::weapons(weapon_count);
    if (cheats_.selected_weapon < 0 || cheats_.selected_weapon >= weapon_count) {
        cheats_.selected_weapon = 0;
    }
    ImGui::SetNextItemWidth(280);
    if (ImGui::BeginCombo("Weapon", weapon_list[cheats_.selected_weapon].label)) {
        for (int i = 0; i < weapon_count; ++i) {
            bool selected = (i == cheats_.selected_weapon);
            if (ImGui::Selectable(weapon_list[i].label, selected)) {
                cheats_.selected_weapon = i;
            }
            if (selected) {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
    }
    const char *selected_id = weapon_list[cheats_.selected_weapon].id;
    ImGui::TextDisabled("Script id: %s  (upgraded variants are selectable in the list too)", selected_id);

    if (ImGui::Button("Give weapon", ImVec2(180, 0))) {
        action(cheats_.give_weapon(selected_id, false));
    }
    ImGui::SameLine();
    if (ImGui::Button("Give Pack-a-Punch", ImVec2(180, 0))) {
        action(cheats_.give_weapon(selected_id, true));
    }
    ImGui::SameLine();
    if (ImGui::Button("Max ammo", ImVec2(140, 0))) {
        action(cheats_.max_ammo());
    }

    ImGui::Spacing();
    ImGui::SetNextItemWidth(260);
    ImGui::InputText("Custom weapon id", &cheats_.custom_weapon_id);
    if (ImGui::Button("Give custom", ImVec2(180, 0)) && !cheats_.custom_weapon_id.empty()) {
        action(cheats_.give_weapon(cheats_.custom_weapon_id, false));
    }
    ImGui::SameLine();
    if (ImGui::Button("Give custom upgraded", ImVec2(180, 0)) && !cheats_.custom_weapon_id.empty()) {
        action(cheats_.give_weapon(cheats_.custom_weapon_id, true));
    }
    ImGui::EndDisabled();

    section("UPGRADED STARTER PACK");
    ImGui::TextWrapped("Queues console give commands for upgraded M1911 and MP5K as soon as you spawn. "
                       "This gives the weapons in the current match; overriding the spawn loadout "
                       "itself needs a verified loadout offset.");
    ImGui::BeginDisabled(!console_ready());
    if (ImGui::Button("Give upgraded starter pack", ImVec2(260, 0))) {
        run_console_sequence("Upgraded starter pack", { "give m1911_upgraded_zm", "give mp5k_upgraded_zm" });
    }
    ImGui::SameLine();
    if (ImGui::Button("Give Ray Gun + Monkey Bombs", ImVec2(240, 0))) {
        run_console_sequence("Wonder pack", { "give ray_gun_zm", "give zombie_cymbal_monkey" });
    }
    ImGui::EndDisabled();

    section("NOTES");
    ImGui::TextWrapped("Weapon ids follow the BO1 Zombies asset names (for example rottweil72_zm = Olympia, "
                       "ithaca_zm = Stakeout, zombie_cymbal_monkey = Monkey Bomb). Every weapon's "
                       "Pack-a-Punch variant is listed as a separate '(Upgraded)' entry; the custom "
                       "id field accepts any script name.");
}

/* ------------------------------------------------------------------------- */
/* Zombies tab                                                               */
/* ------------------------------------------------------------------------- */

void ModMenu::draw_zombies_tab()
{
    section("CONSOLE CONTROL");
    ImGui::BeginDisabled(!console_ready());
    if (ImGui::Button("Zombies ignore me (notarget)", ImVec2(240, 0))) {
        action(cheats_.console_command("notarget"));
    }
    ImGui::SameLine();
    if (ImGui::Button("Quick restart (fast_restart)", ImVec2(240, 0))) {
        action(cheats_.quick_restart());
    }
    ImGui::EndDisabled();
    ImGui::TextDisabled("notarget toggles zombie target acquisition via the developer console.");

    section("ENTITY CONTROLS");
    unsupported_note("Kill all, freeze zombies, stop spawning and health/damage multipliers need "
                     "verified entity-list and AI offsets for this build (v0.1.0 ships none). "
                     "The controls below are shown for transparency and are disabled until offsets exist.");
    ImGui::BeginDisabled(true);
    if (ImGui::Button("Kill all zombies", ImVec2(200, 0))) {
        action(cheats_.kill_zombies());
    }
    ImGui::SameLine();
    if (ImGui::Button("Freeze zombies: OFF", ImVec2(200, 0))) {
        action(cheats_.toggle_freeze_zombies());
    }
    ImGui::SameLine();
    if (ImGui::Button("Stop spawning: OFF", ImVec2(200, 0))) {
        (void)cheats_.stop_spawning_on;
    }
    ImGui::SliderFloat("Zombie health multiplier", &cheats_.zombie_health_multiplier, 1.0f, 10.0f, "%.1fx");
    ImGui::SliderFloat("Zombie damage multiplier", &cheats_.zombie_damage_multiplier, 1.0f, 10.0f, "%.1fx");
    ImGui::EndDisabled();

    section("POWER-UPS");
    ImGui::TextWrapped("Power-up spawning is not exposed by a verified console command or offset yet. "
                       "When the entity/api mapping is researched it will be added here.");
}

/* ------------------------------------------------------------------------- */
/* Round tab                                                                 */
/* ------------------------------------------------------------------------- */

void ModMenu::draw_round_tab()
{
    section("ROUND CONTROL");
    if (!cheats_.round_supported()) {
        unsupported_note("Round editing requires a verified round-counter pointer path for this build. "
                         "See docs/offset-research.md; no offsets are guessed.");
    } else {
        int current = 0;
        ActionResult r = cheats_.read_round(current);
        if (r.ok) {
            ImGui::TextColored(theme_for(cfg_.theme).accent, "Current round: %d", current);
        } else {
            ImGui::TextDisabled("Current round: not resolvable right now");
        }
    }
    ImGui::BeginDisabled(!cheats_.round_supported());
    ImGui::SetNextItemWidth(160);
    ImGui::InputInt("Round value", &cheats_.round_input, 1, 5);
    if (cheats_.round_input < 1) {
        cheats_.round_input = 1;
    }
    if (ImGui::Button("Set round", ImVec2(150, 0))) {
        action(cheats_.set_round(cheats_.round_input));
    }
    ImGui::SameLine();
    if (ImGui::Button("Next round (F8)", ImVec2(150, 0))) {
        action(cheats_.next_round());
    }
    ImGui::SameLine();
    if (ImGui::Button("-1", ImVec2(60, 0))) {
        cheats_.round_input = std::max(1, cheats_.round_input - 1);
    }
    ImGui::SameLine();
    if (ImGui::Button("+1", ImVec2(60, 0))) {
        cheats_.round_input += 1;
    }
    ImGui::SameLine();
    if (ImGui::Button("+5", ImVec2(60, 0))) {
        cheats_.round_input += 5;
    }
    ImGui::EndDisabled();

    section("NOTES");
    ImGui::TextWrapped("The round counter is read/written directly once its verified pointer path is configured. "
                       "Changing it can desync wave scripts; use it in solo matches only.");
}

/* ------------------------------------------------------------------------- */
/* Perks tab                                                                 */
/* ------------------------------------------------------------------------- */

void ModMenu::draw_perks_tab()
{
    section("PERKS");
    unsupported_note("Perk ownership lives in engine structures rather than a stable console command. "
                     "Granting perks requires verified perk-array offsets for this build; the actions "
                     "below report unavailable until that research is added.");
    if (ImGui::Button("Grant all perks (F6)", ImVec2(220, 0))) {
        action(cheats_.all_perks());
    }
    ImGui::Spacing();
    int count = Cheats::perk_count();
    for (int i = 0; i < count; ++i) {
        ImGui::PushID(i);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(Cheats::perk_name(i));
        ImGui::SameLine(300.0f * cfg_.overlay_scale);
        ImGui::BeginDisabled(true);
        if (ImGui::Button("Grant", ImVec2(110, 0))) {
            action(cheats_.grant_perk(Cheats::perk_name(i)));
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::TextDisabled(cheats_.perk_active[i] ? "active" : "not granted");
        ImGui::PopID();
    }
}

/* ------------------------------------------------------------------------- */
/* Teleport tab                                                              */
/* ------------------------------------------------------------------------- */

void ModMenu::draw_teleport_tab()
{
    section("POSITION SLOTS");
    if (!cheats_.position_supported()) {
        unsupported_note("Save/teleport needs a verified local-player position offset for this build. "
                         "Slot memory still works for testing the UI, but reading/writing the game "
                         "position stays disabled until the offset is added to signatures.hpp.");
    }
    ImGui::TextUnformatted("Active slot");
    for (int i = 0; i < 3; ++i) {
        if (i > 0) ImGui::SameLine();
        char label[32];
        snprintf(label, sizeof(label), "Slot %d", i + 1);
        if (ImGui::RadioButton(label, &cheats_.teleport_slot, i)) {
            /* selection only; coordinates are shown below */
        }
    }
    int slot = cheats_.teleport_slot;
    if (cheats_.teleport_saved[slot]) {
        ImGui::TextColored(theme_for(cfg_.theme).accent, "Saved: %.1f, %.1f, %.1f",
                           cheats_.teleport_pos[slot][0], cheats_.teleport_pos[slot][1],
                           cheats_.teleport_pos[slot][2]);
    } else {
        ImGui::TextDisabled("Slot %d is empty", slot + 1);
    }
    if (ImGui::Button("Save current position (F9)", ImVec2(230, 0))) {
        action(cheats_.save_position(slot));
    }
    ImGui::SameLine();
    if (ImGui::Button("Teleport to slot (F10)", ImVec2(230, 0))) {
        action(cheats_.teleport_to_slot(slot));
    }

    section("MANUAL COORDINATES");
    ImGui::BeginDisabled(!cheats_.position_supported());
    ImGui::SetNextItemWidth(110);
    ImGui::InputFloat("X", &teleport_manual_[0], 10.0f, 100.0f, "%.1f");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(110);
    ImGui::InputFloat("Y", &teleport_manual_[1], 10.0f, 100.0f, "%.1f");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(110);
    ImGui::InputFloat("Z", &teleport_manual_[2], 10.0f, 100.0f, "%.1f");
    ImGui::SameLine();
    if (ImGui::Button("Apply coordinates")) {
        bool ok = bridge_.write_position(teleport_manual_);
        notify(ok ? "Teleported to manual coordinates" : "Could not write position", !ok);
    }
    ImGui::EndDisabled();
    ImGui::TextWrapped("Tip: save a slot on solid ground before testing teleport; writing bad coordinates "
                       "can drop you out of the map.");
}

/* ------------------------------------------------------------------------- */
/* Hotkeys tab                                                               */
/* ------------------------------------------------------------------------- */

void ModMenu::draw_hotkeys_tab()
{
    section("HOTKEY BINDINGS");
    ImGui::SetNextItemWidth(260);
    ImGui::InputTextWithHint("##hotkey_filter", "Filter actions...", &hotkey_filter_);
    ImGui::SameLine();
    if (ImGui::Button("Reset all to defaults")) {
        hotkeys_.reset_all();
        notify("All hotkeys reset to defaults", false);
    }
    if (hotkeys_.capturing()) {
        ImGui::SameLine();
        if (ImGui::Button("Cancel capture (Esc)")) {
            hotkeys_.cancel_capture();
        }
    }
    ImGui::Spacing();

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

    if (ImGui::BeginTable("##hotkeys_table", 3,
                          ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH |
                              ImGuiTableFlags_SizingStretchProp |
                              ImGuiTableFlags_ScrollY)) {
        ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Binding", ImGuiTableColumnFlags_WidthFixed, 170.0f);
        ImGui::TableSetupColumn("Reset", ImGuiTableColumnFlags_WidthFixed, 70.0f);
        ImGui::TableHeadersRow();

        for (int i = 0; i < ZM_HOTKEY_DEFAULT_COUNT; ++i) {
            const ZmHotkeyDefault &def = ZM_HOTKEY_DEFAULTS[i];
            std::string searchable = std::string(def.label) + " " + def.description + " " + def.config_key;
            if (!contains_ci(searchable, hotkey_filter_)) {
                continue;
            }
            ImGui::PushID(i);
            ImGui::TableNextRow();

            ImGui::TableSetColumnIndex(0);
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(def.label);
            ImGui::TextDisabled("%s", def.description);

            ImGui::TableSetColumnIndex(1);
            bool capturing_this = hotkeys_.capturing() &&
                                  hotkeys_.capture_action() == def.id;
            std::string binding = hotkeys_.binding(def.id);
            if (capturing_this) {
                binding = "Press a key...";
            } else if (conflict_count(i) > 1) {
                binding += "  (!)";
            }
            if (ImGui::Button(binding.c_str(), ImVec2(-1, 0))) {
                hotkeys_.begin_capture(def.id);
                notify(std::string("Capturing hotkey for ") + def.label + " - press a key combo, Esc cancels", false);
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
            if (ImGui::SmallButton("Reset")) {
                hotkeys_.set_binding(def.id, "");
                notify(std::string("Reset ") + def.label + " to " + def.default_key, false);
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::TextWrapped("Syntax: single keys (+, 1, F1, Home, letters), modifiers "
                       "(Ctrl+, Alt+, Shift+) and Mouse3/Mouse4/Mouse5. Bindings save immediately to config.ini.");
}

/* ------------------------------------------------------------------------- */
/* Settings tab                                                              */
/* ------------------------------------------------------------------------- */

void ModMenu::draw_settings_tab()
{
    section("APPEARANCE");
    float scale = cfg_.overlay_scale;
    ImGui::SetNextItemWidth(260);
    if (ImGui::SliderFloat("Overlay scale", &scale, 0.75f, 1.75f, "%.2fx")) {
        cfg_.overlay_scale = scale;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        config_save_overlay(cfg_);
        mod_menu_apply_style(cfg_);
    }

    float opacity_pct = cfg_.overlay_opacity * 100.0f;
    ImGui::SetNextItemWidth(260);
    if (ImGui::SliderFloat("Overlay opacity", &opacity_pct, 50.0f, 100.0f, "%.0f%%")) {
        cfg_.overlay_opacity = opacity_pct / 100.0f;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        config_save_overlay(cfg_);
    }

    bool show_fps = cfg_.show_fps;
    if (ImGui::Checkbox("Show FPS counter", &show_fps)) {
        cfg_.show_fps = show_fps;
        config_save_overlay(cfg_);
    }

    const ThemeDef *current_theme = &theme_for(cfg_.theme);
    if (ImGui::BeginCombo("Accent theme", current_theme->label)) {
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

    section("CONSOLE BRIDGE");
    ImGui::TextDisabled("Status: %s", console_ready()
                            ? "enabled (synthetic console input, sv_cheats 1 auto-issued)"
                            : "disabled (enable Developer console in the launcher and relaunch)");
    ImGui::SetNextItemWidth(360);
    ImGui::InputTextWithHint("##console_input", "Quick console command (e.g. notarget)", &cheats_.console_input);
    ImGui::SameLine();
    ImGui::BeginDisabled(!console_ready() || cheats_.console_input.empty());
    if (ImGui::Button("Run")) {
        action(cheats_.console_command(cheats_.console_input));
    }
    ImGui::EndDisabled();

    section("CONFIGURATION");
    ImGui::TextWrapped("Config: %s", cfg_.path.c_str());
    ImGui::TextWrapped("Overlay log: %s", zm_log::path().c_str());
    if (ImGui::Button("Reload config.ini")) {
        if (config_load(cfg_)) {
            hotkeys_.reload();
            mod_menu_apply_style(cfg_);
            notify("Reloaded config.ini", false);
        } else {
            notify("config.ini not found; defaults kept", true);
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Save overlay settings")) {
        bool ok = config_save_overlay(cfg_);
        notify(ok ? "Overlay settings saved to config.ini" : "Could not save config.ini", !ok);
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset hotkeys")) {
        hotkeys_.reset_all();
        notify("All hotkeys reset to defaults", false);
    }

    section("SCOPE");
    ImGui::TextWrapped("Version %s  ·  Solo/offline modded-lobby menu. No network, Steam, or "
                       "anti-cheat interaction. Gameplay memory cheats only run when a verified "
                       "pointer path exists for this BlackOps.exe build; otherwise they report "
                       "unavailable (see docs/offset-research.md).", ZM_VERSION);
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
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 18.0f, io.DisplaySize.y - 18.0f),
                            ImGuiCond_Always, ImVec2(1.0f, 1.0f));
    ImGui::SetNextWindowBgAlpha(0.92f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 10.0f));
    if (ImGui::Begin("##zm_toasts", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                         ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoNav |
                         ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_NoFocusOnAppearing)) {
        ImGui::PushTextWrapPos(380.0f);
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
    ImGui::PopStyleVar(2);
}
