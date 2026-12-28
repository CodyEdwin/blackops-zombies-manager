/*
 * mod_menu.cpp - Dear ImGui modded-lobby menu for Black Ops Zombies.
 */
#include "mod_menu.hpp"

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

} /* namespace */

void mod_menu_apply_style(const ZMConfig &cfg)
{
    ImGuiStyle &style = ImGui::GetStyle();
    style = ImGuiStyle();
    const ThemeDef &theme = theme_for(cfg.theme);

    style.WindowPadding = ImVec2(14.0f, 12.0f);
    style.FramePadding = ImVec2(10.0f, 6.0f);
    style.ItemSpacing = ImVec2(10.0f, 8.0f);
    style.ItemInnerSpacing = ImVec2(8.0f, 6.0f);
    style.CellPadding = ImVec2(8.0f, 6.0f);
    style.ScrollbarSize = 12.0f;
    style.GrabMinSize = 12.0f;
    style.WindowRounding = 12.0f;
    style.ChildRounding = 10.0f;
    style.FrameRounding = 8.0f;
    style.PopupRounding = 8.0f;
    style.ScrollbarRounding = 8.0f;
    style.GrabRounding = 7.0f;
    style.TabRounding = 8.0f;
    style.WindowBorderSize = 1.0f;
    style.ChildBorderSize = 1.0f;
    style.FrameBorderSize = 0.0f;
    style.TabBorderSize = 0.0f;
    style.WindowTitleAlign = ImVec2(0.0f, 0.5f);

    ImVec4 *c = style.Colors;
    c[ImGuiCol_Text] = ImVec4(0.91f, 0.95f, 0.93f, 1.00f);
    c[ImGuiCol_TextDisabled] = ImVec4(0.48f, 0.56f, 0.59f, 1.00f);
    c[ImGuiCol_WindowBg] = ImVec4(0.043f, 0.060f, 0.072f, cfg.overlay_opacity);
    c[ImGuiCol_ChildBg] = ImVec4(0.055f, 0.078f, 0.094f, 0.78f);
    c[ImGuiCol_PopupBg] = ImVec4(0.055f, 0.078f, 0.094f, 0.98f);
    c[ImGuiCol_Border] = ImVec4(0.14f, 0.21f, 0.24f, 1.00f);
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
    ImGui::TextColored(theme_for(cfg_.theme).accent, "%s", title);
    ImGui::Separator();
}

void ModMenu::unsupported_note(const char *text)
{
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.74f, 0.40f, 1.0f));
    ImGui::TextWrapped("%s", text);
    ImGui::PopStyleColor();
}

bool ModMenu::draw_header()
{
    const ThemeDef &theme = theme_for(cfg_.theme);
    ImGui::TextColored(theme.accent, "ZOMBIES MANAGER");
    ImGui::SameLine();
    ImGui::TextDisabled("·  MODDED LOBBY  ·  SOLO / OFFLINE");
    if (cfg_.show_fps) {
        ImGui::SameLine();
        ImGui::TextDisabled("|  %.0f FPS", ImGui::GetIO().Framerate);
    }
    const std::string &toggle_binding = hotkeys_.binding(ZM_ACTION_TOGGLE_MENU);
    std::string close_label = "Close [" + (toggle_binding.empty() ? std::string("+") : toggle_binding) + "]";
    ImGui::SameLine(ImGui::GetWindowWidth() - 140.0f * cfg_.overlay_scale);
    bool close_clicked = ImGui::SmallButton(close_label.c_str());
    ImGui::Separator();
    if (console_ready()) {
        ImGui::TextColored(ImVec4(0.62f, 1.0f, 0.45f, 1.0f), "CONSOLE READY");
    } else {
        ImGui::TextColored(ImVec4(1.0f, 0.60f, 0.45f, 1.0f), "CONSOLE DISABLED");
    }
    ImGui::SameLine();
    ImGui::TextDisabled("|  Config: %s", cfg_.path.c_str());
    ImGui::Spacing();
    return close_clicked;
}

void ModMenu::draw(bool &show_menu)
{
    ImGuiIO &io = ImGui::GetIO();
    /* Live opacity update for the main window background. */
    ImGui::GetStyle().Colors[ImGuiCol_WindowBg].w = cfg_.overlay_opacity;

    ImGui::SetNextWindowSize(ImVec2(880.0f * cfg_.overlay_scale, 620.0f * cfg_.overlay_scale),
                             ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f),
                            ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));

    bool open = true;
    if (ImGui::Begin("Black Ops Zombies Manager  -  Mod Menu", &open,
                     ImGuiWindowFlags_NoCollapse)) {
        if (draw_header()) {
            show_menu = false;
        }

        if (hotkeys_.capturing()) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.78f, 0.35f, 1.0f));
            ImGui::TextWrapped("Capturing hotkey for '%s' - press a key combination, or Esc to cancel.",
                               zm_hotkey_config_key((ZmActionId)hotkeys_.capture_action()));
            ImGui::PopStyleColor();
        }

        float body_height = ImGui::GetContentRegionAvail().y - 24.0f * cfg_.overlay_scale;
        if (body_height < 80.0f) body_height = 80.0f;

        if (ImGui::BeginTabBar("##zm_tabs", ImGuiTabBarFlags_FittingPolicyScroll)) {
            struct TabInfo {
                const char *name;
                void (ModMenu::*draw_fn)();
            };
            const TabInfo tabs[] = {
                { "Player",  &ModMenu::draw_player_tab },
                { "Weapons", &ModMenu::draw_weapons_tab },
                { "Zombies", &ModMenu::draw_zombies_tab },
                { "Round",   &ModMenu::draw_round_tab },
                { "Perks",   &ModMenu::draw_perks_tab },
                { "Teleport",&ModMenu::draw_teleport_tab },
                { "Hotkeys", &ModMenu::draw_hotkeys_tab },
                { "Settings",&ModMenu::draw_settings_tab }
            };
            for (const TabInfo &tab : tabs) {
                if (ImGui::BeginTabItem(tab.name)) {
                    if (ImGui::BeginChild("##tab_body", ImVec2(0.0f, body_height),
                                          ImGuiChildFlags_None,
                                          ImGuiWindowFlags_NoBackground)) {
                        (this->*tab.draw_fn)();
                    }
                    ImGui::EndChild();
                    ImGui::EndTabItem();
                }
            }
            ImGui::EndTabBar();
        }

        ImGui::Separator();
        ImGui::TextDisabled("Solo / offline only  ·  Hotkeys active while the game is focused  ·  Changes save automatically");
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
    ImGui::TextDisabled("Script id: %s", selected_id);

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
        run_console_sequence("Wonder pack", { "give ray_gun_zm", "give monkey_bomb_zm" });
    }
    ImGui::EndDisabled();

    section("NOTES");
    ImGui::TextWrapped("Weapon ids follow the BO1 Zombies '<name>_zm' convention; upgraded variants use "
                       "'<name>_upgraded_zm'. If a specific id is rejected by the console, use the "
                       "custom field to try another script name. Console output confirms acceptance.");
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
