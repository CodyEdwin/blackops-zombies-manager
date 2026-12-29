/*
 * lobby.cpp - "BLACK OPS ZOMBIES" in-game main menu.
 *
 * A full-screen replacement for the stock Black Ops frontend. The visual
 * language riffs on the original Black Ops Zombies menu: warm ember/amber on
 * near-black, grunge slashes, film grain and scanlines, a big distressed
 * amber ZOMBIES wordmark with a dark drop shadow, an uppercase map list with
 * slanted amber selection bars, and a "mission card" for the selected map
 * with a big parallelogram PLAY button. Own twist: a pulsing MODDED LOBBY
 * badge, live version/mode readout and the game-mode slot for future modes.
 *
 * All geometry is authored at 900p and multiplied by the actual display
 * height so the layout holds from 800x600 up to 4K.
 */
#include "lobby.hpp"

#include "imgui.h"
#include "game_modes.hpp"
#include "log.hpp"
#include "overlay_fonts.hpp"
#include "zm_actions.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace {

/* All Zombies maps shipped with the Collection Edition: base maps first, then
 * DLC in release order (Rezurrection remasters last). Ids are the exact
 * console `map <id>` names used by the engine. */
const LobbyMenu::MapEntry kMaps[] = {
    { "zombie_theater", "Kino der Toten", "BASE MAP",
      "The classic theater premiere. Stage, alley, teleporter and Pack-a-Punch." },
    { "zombie_pentagon", "Five", "BASE MAP",
      "The Pentagon war room with JFK, Nixon, McNamara and Castro." },
    { "zombietron", "Dead Ops Arcade", "BASE MAP",
      "Top-down twin-stick arcade zombie action." },
    { "zombie_cosmodrome", "Ascension", "DLC · FIRST STRIKE",
      "Soviet cosmodrome with lunar landers, space monkeys and Gersh devices." },
    { "zombie_coast", "Call of the Dead", "DLC · ESCALATION",
      "Frozen Siberian lighthouse with George A. Romero and scavenger hunts." },
    { "zombie_temple", "Shangri-La", "DLC · ANNIHILATION",
      "Jungle temple with minecarts, monkeys and the focusing stone." },
    { "zombie_moon", "Moon", "DLC · REZURRECTION",
      "Lunar base with low gravity, excavators and the Easter egg." },
    { "zombie_cod5_prototype", "Nacht der Untoten", "DLC · REZURRECTION",
      "The original bunker map, remastered for Black Ops." },
    { "zombie_cod5_asylum", "Verrückt", "DLC · REZURRECTION",
      "The asylum map with electro-shock defenses." },
    { "zombie_cod5_sumpf", "Shi No Numa", "DLC · REZURRECTION",
      "Imperial Japanese swamp with Hellhounds and the Wunderwaffe." },
    { "zombie_cod5_factory", "Der Riese", "DLC · REZURRECTION",
      "The Waffenfabrik with teleporters and the Pack-a-Punch machine." },
};
constexpr int kMapCount = (int)(sizeof(kMaps) / sizeof(kMaps[0]));

/* ---- Ember / amber palette (BO1 Zombies menu homage) ------------------- */
const ImU32 kColAmber = IM_COL32(246, 148, 28, 255);
const ImU32 kColAmberHi = IM_COL32(255, 190, 84, 255);
const ImU32 kColAmberDim = IM_COL32(150, 92, 26, 255);
const ImU32 kColEmber = IM_COL32(178, 46, 18, 255);
const ImU32 kColEmberDeep = IM_COL32(104, 22, 12, 255);
const ImU32 kColInk = IM_COL32(12, 8, 6, 255);
const ImU32 kColCard = IM_COL32(22, 16, 12, 236);
const ImU32 kColCardHi = IM_COL32(30, 22, 16, 255);
const ImU32 kColLine = IM_COL32(78, 54, 34, 255);
const ImU32 kColBone = IM_COL32(238, 226, 206, 255);
const ImU32 kColParchment = IM_COL32(206, 190, 166, 255);
const ImU32 kColDust = IM_COL32(140, 122, 100, 255);
const ImU32 kColFaint = IM_COL32(96, 82, 68, 255);

std::string upper_copy(const char *s)
{
    std::string out = s != nullptr ? s : "";
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return (char)std::toupper(c); });
    return out;
}

float text_w(ImFont *f, float size, const char *t)
{
    if (f == nullptr || t == nullptr) {
        return 0.0f;
    }
    if (size <= 0.0f) {
        size = ImGui::GetFontSize();
    }
    return f->CalcTextSizeA(size, FLT_MAX, 0.0f, t).x;
}

void draw_text(ImDrawList *dl, ImFont *f, float size, float x, float y, ImU32 col, const char *t)
{
    if (f != nullptr && t != nullptr) {
        dl->AddText(f, size, ImVec2(x, y), col, t);
    }
}

void draw_text_right(ImDrawList *dl, ImFont *f, float size, float right_x, float y, ImU32 col,
                     const char *t)
{
    draw_text(dl, f, size, right_x - text_w(f, size, t), y, col, t);
}

/* Slanted parallelogram spanning [x, x+w] with a left edge leaning right at
 * the top by `skew` pixels (BO1 menu highlight shape). */
void add_parallelogram(ImDrawList *dl, float x, float y, float w, float h, float skew, ImU32 fill)
{
    const ImVec2 pts[4] = {
        ImVec2(x + skew, y),
        ImVec2(x + w, y),
        ImVec2(x + w - skew, y + h),
        ImVec2(x, y + h),
    };
    dl->AddConvexPolyFilled(pts, 4, fill);
}

void stroke_parallelogram(ImDrawList *dl, float x, float y, float w, float h, float skew, ImU32 col,
                          float thickness)
{
    const ImVec2 pts[4] = {
        ImVec2(x + skew, y),
        ImVec2(x + w, y),
        ImVec2(x + w - skew, y + h),
        ImVec2(x, y + h),
    };
    dl->AddPolyline(pts, 4, col, ImDrawFlags_Closed, thickness);
}

/* Simple word wrap for the map description; returns the height used. */
float draw_wrapped(ImDrawList *dl, ImFont *f, float size, float x, float y, float width,
                   float line_h, ImU32 col, const char *text)
{
    if (f == nullptr || text == nullptr) {
        return 0.0f;
    }
    float used = 0.0f;
    std::string line;
    const char *p = text;
    while (*p != '\0') {
        const char *start = p;
        while (*p != '\0' && *p != ' ') {
            ++p;
        }
        const std::string word(start, (size_t)(p - start));
        const std::string trial = line.empty() ? word : line + " " + word;
        if (!line.empty() && f->CalcTextSizeA(size, FLT_MAX, 0.0f, trial.c_str()).x > width) {
            dl->AddText(f, size, ImVec2(x, y + used), col, line.c_str());
            used += line_h;
            line = word;
        } else {
            line = trial;
        }
        while (*p == ' ') {
            ++p;
        }
    }
    if (!line.empty()) {
        dl->AddText(f, size, ImVec2(x, y + used), col, line.c_str());
        used += line_h;
    }
    return used;
}

/* Deterministic film grain: a sparse set of faint dust specks that change
 * every few frames (cheap, no assets, adds the BO1 horror-film texture). */
void draw_grain(ImDrawList *dl, float W, float H, unsigned seed, float s)
{
    unsigned r = seed * 1664525u + 1013904223u;
    const int count = 150;
    for (int i = 0; i < count; ++i) {
        r = r * 1664525u + 1013904223u;
        const float x = (float)((r >> 8) & 0xFFFF) / 65535.0f * W;
        r = r * 1664525u + 1013904223u;
        const float y = (float)((r >> 8) & 0xFFFF) / 65535.0f * H;
        const unsigned a = 14u + ((r >> 16) & 0x1Fu);
        const float sz = ((i & 7) == 0 ? 2.0f : 1.0f) * s;
        dl->AddRectFilled(ImVec2(x, y), ImVec2(x + sz, y + sz), IM_COL32(255, 226, 190, a));
    }
}

} /* namespace */

int LobbyMenu::map_count()
{
    return kMapCount;
}

const LobbyMenu::MapEntry &LobbyMenu::map(int index)
{
    if (index < 0) {
        index = 0;
    }
    if (index >= kMapCount) {
        index = kMapCount - 1;
    }
    return kMaps[index];
}

bool LobbyMenu::ready() const
{
    return phase_ == kLobby && (long)(GetTickCount() - ready_ms_) >= 0;
}

void LobbyMenu::arm_mouse()
{
    mouse_pos_valid_ = false;
    mouse_moved_ = false;
}

void LobbyMenu::launch_map(GameBridge &bridge, int index)
{
    if (index < 0 || index >= kMapCount) {
        return;
    }
    const MapEntry &m = map(index);
    ActionResult r = bridge.execute_console(std::string("map ") + m.id);
    if (r.ok) {
        phase_ = kLoading;
        loading_ms_ = GetTickCount();
        ZM_LOG_INFO("Lobby: starting '%s' (%s) - mode %s", m.name, m.id, game_modes::at(mode_).name.c_str());
    } else {
        ZM_LOG_WARN("Lobby: could not start '%s': %s", m.id, r.message.c_str());
    }
}

void LobbyMenu::update(GameBridge &bridge, bool cl_ingame)
{
    const DWORD now = GetTickCount();
    if (boot_ms_ == 0) {
        boot_ms_ = now;
    }
    switch (phase_) {
    case kBoot:
        /* Dismiss the stock "press any key" intro once so the frontend
         * loads behind our overlay; the lobby becomes interactive shortly
         * after. */
        if (!intro_sent_ && now - boot_ms_ >= 6000) {
            bridge.send_key_tap(VK_SPACE);
            intro_sent_ = true;
            ready_ms_ = now + 1200;
            ZM_LOG_INFO("Lobby: dismissed stock intro screen; preparing zombies lobby");
        }
        if (intro_sent_ && (long)(now - ready_ms_) >= 0) {
            phase_ = kLobby;
            arm_mouse();
            ZM_LOG_INFO("Lobby: BLACK OPS ZOMBIES menu shown (%d maps, mode '%s')", kMapCount,
                        game_modes::at(0).name.c_str());
        }
        break;
    case kLobby:
        if (cl_ingame) {
            phase_ = kInMatch;
            left_game_ms_ = 0;
            ZM_LOG_INFO("Lobby: engine entered a match (cl_ingame=1); hiding lobby");
        }
        break;
    case kLoading:
        if (cl_ingame) {
            phase_ = kInMatch;
            left_game_ms_ = 0;
            ZM_LOG_INFO("Lobby: map loaded (cl_ingame=1)");
        } else if (now - loading_ms_ >= 30000) {
            phase_ = kLobby;
            ready_ms_ = now;
            arm_mouse();
            ZM_LOG_WARN("Lobby: map load timed out; returning to lobby");
        }
        break;
    case kInMatch:
        if (!cl_ingame) {
            if (left_game_ms_ == 0) {
                left_game_ms_ = now;
            } else if (now - left_game_ms_ >= 2500) {
                phase_ = kLobby;
                left_game_ms_ = 0;
                ready_ms_ = now;
                arm_mouse();
                ZM_LOG_INFO("Lobby: left the match; BLACK OPS ZOMBIES menu shown");
            }
        } else {
            left_game_ms_ = 0;
        }
        break;
    default:
        break;
    }
}

void LobbyMenu::draw(GameBridge &bridge, ZMConfig &cfg, bool mod_menu_open,
                     bool &open_mod_menu, bool &quit_game)
{
    (void)cfg;
    ImGuiIO &io = ImGui::GetIO();
    const float W = io.DisplaySize.x > 1.0f ? io.DisplaySize.x : 800.0f;
    const float H = io.DisplaySize.y > 1.0f ? io.DisplaySize.y : 600.0f;
    float s = H / 900.0f;
    if (s < 0.45f) {
        s = 0.45f;
    }
    if (s > 2.5f) {
        s = 2.5f;
    }
    ImFont *ft = overlay::fonts().title;
    ImFont *fu = overlay::fonts().ui;
    ImFont *fs = overlay::fonts().small;
    if (ft == nullptr) {
        ft = ImGui::GetFont();
    }
    if (fu == nullptr) {
        fu = ft;
    }
    if (fs == nullptr) {
        fs = fu;
    }

    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(W, H));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.043f, 0.035f, 0.027f, 1.0f));
    ImGui::Begin("##zombies_lobby", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_NoBringToFrontOnFocus |
                     ImGuiWindowFlags_NoNavFocus);
    ImDrawList *dl = ImGui::GetWindowDrawList();

    const DWORD now = GetTickCount();
    const bool input_ok = !mod_menu_open;
    const bool can_play = input_ok && ready();
    {
        const ImVec2 mp = io.MousePos;
        if (!mouse_pos_valid_) {
            mouse_pos_valid_ = true;
            mouse_last_x_ = mp.x;
            mouse_last_y_ = mp.y;
        } else if (!mouse_moved_ && (std::fabs(mp.x - mouse_last_x_) > 3.0f ||
                                     std::fabs(mp.y - mouse_last_y_) > 3.0f)) {
            mouse_moved_ = true;
        }
    }

    /* ---------------- grunge backdrop ---------------- */
    dl->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(W, H), IM_COL32(30, 19, 12, 255),
                                IM_COL32(22, 15, 11, 255), IM_COL32(7, 5, 4, 255),
                                IM_COL32(9, 6, 5, 255));
    /* Ember glow sweeping in from the lower left. */
    dl->AddRectFilledMultiColor(ImVec2(0.0f, H * 0.42f), ImVec2(W * 0.62f, H),
                                IM_COL32(150, 58, 16, 0), IM_COL32(150, 58, 16, 0),
                                IM_COL32(120, 40, 12, 54), IM_COL32(165, 66, 18, 78));
    /* Top-right cold vignette so the badge/version area reads cleanly. */
    dl->AddRectFilledMultiColor(ImVec2(W * 0.55f, 0.0f), ImVec2(W, H * 0.5f),
                                IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 110),
                                IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0));
    /* Diagonal grunge slashes. */
    {
        auto slash = [&](float x, float y, float len, float thick, ImU32 col) {
            dl->AddQuadFilled(ImVec2(x, y), ImVec2(x + len, y - len * 0.38f),
                              ImVec2(x + len, y - len * 0.38f + thick), ImVec2(x, y + thick), col);
        };
        slash(W * 0.52f, H * 0.10f, 210.0f * s, 3.0f * s, IM_COL32(0, 0, 0, 60));
        slash(W * 0.70f, H * 0.86f, 260.0f * s, 5.0f * s, IM_COL32(0, 0, 0, 70));
        slash(W * 0.30f, H * 0.03f, 130.0f * s, 2.0f * s, IM_COL32(246, 148, 28, 20));
        slash(W * 0.06f, H * 0.78f, 300.0f * s, 4.0f * s, IM_COL32(0, 0, 0, 55));
        slash(W * 0.60f, H * 0.55f, 160.0f * s, 2.0f * s, IM_COL32(246, 148, 28, 14));
    }
    /* Film scanlines + grain. */
    for (float y = 0.0f; y < H; y += 6.0f * s) {
        dl->AddRectFilled(ImVec2(0.0f, y), ImVec2(W, y + 1.0f * s), IM_COL32(0, 0, 0, 26));
    }
    draw_grain(dl, W, H, (unsigned)(now / 70u), s);
    /* Left ember spine. */
    dl->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(6.0f * s, H), kColAmber);
    dl->AddRectFilled(ImVec2(6.0f * s, 0.0f), ImVec2(8.0f * s, H), IM_COL32(120, 24, 10, 255));

    /* ---------------- geometry ---------------- */
    const float margin = 50.0f * s;
    const float left_w = (W - 2.0f * margin) * 0.455f;
    const float gap = 30.0f * s;
    const float right_x = margin + left_w + gap;
    const float right_w = W - margin - right_x;
    const float logo_y = 60.0f * s;
    const float logo_size = 108.0f * s;
    const float list_top = logo_y + logo_size + 34.0f * s;
    const float row_h = 39.0f * s;
    const float row_gap = 3.0f * s;
    const float skew = 12.0f * s;

    /* ---------------- wordmark ---------------- */
    {
        const char *brand = "B L A C K   O P S";
        draw_text(dl, fs, 21.0f * s, margin + 3.0f * s, 30.0f * s, IM_COL32(0, 0, 0, 180), brand);
        draw_text(dl, fs, 21.0f * s, margin + 2.0f * s, 29.0f * s, kColAmber, brand);

        const char *logo = "ZOMBIES";
        /* Distressed stack: black drop, ember echo, amber body, pale sheen. */
        draw_text(dl, ft, logo_size, margin + 6.0f * s, logo_y + 7.0f * s, IM_COL32(0, 0, 0, 190), logo);
        draw_text(dl, ft, logo_size, margin + 3.0f * s, logo_y + 3.5f * s, kColEmberDeep, logo);
        draw_text(dl, ft, logo_size, margin, logo_y, kColAmber, logo);
        draw_text(dl, ft, logo_size, margin - 1.5f * s, logo_y - 1.5f * s, IM_COL32(255, 220, 140, 70),
                  logo);
        /* Double-print glitch tick on the right edge of the wordmark. */
        const float lw = text_w(ft, logo_size, logo);
        dl->AddRectFilled(ImVec2(margin + lw + 10.0f * s, logo_y + 14.0f * s),
                          ImVec2(margin + lw + 18.0f * s, logo_y + logo_size - 10.0f * s),
                          IM_COL32(178, 46, 18, 160));
        dl->AddRectFilled(ImVec2(margin + lw + 24.0f * s, logo_y + 30.0f * s),
                          ImVec2(margin + lw + 28.0f * s, logo_y + logo_size - 26.0f * s),
                          IM_COL32(246, 148, 28, 110));
    }
    /* Subtitle strip under the wordmark. */
    {
        const float ty = list_top - 24.0f * s;
        dl->AddRectFilled(ImVec2(margin, ty), ImVec2(margin + 190.0f * s, ty + 2.0f * s), kColEmber);
        char sub[128];
        std::snprintf(sub, sizeof(sub), "MODDED ZOMBIES LOBBY   ·   %d MAPS", kMapCount);
        draw_text(dl, fs, 16.0f * s, margin + 4.0f * s, ty + 8.0f * s, kColDust, sub);
    }

    /* ---------------- top-right badge & readout ---------------- */
    {
        const char *badge = "MODDED LOBBY";
        const float bw = text_w(fs, 17.0f * s, badge) + 36.0f * s;
        const float bh = 31.0f * s;
        const float bx = W - margin - bw;
        const float by = 30.0f * s;
        add_parallelogram(dl, bx, by, bw, bh, 7.0f * s, kColEmber);
        draw_text(dl, fs, 17.0f * s, bx + 18.0f * s, by + 6.0f * s, kColBone, badge);
        /* Pulsing amber dot. */
        const float pulse = 0.55f + 0.45f * std::sin((float)(now % 1400u) / 1400.0f * 6.28318f);
        dl->AddCircleFilled(ImVec2(bx - 12.0f * s, by + bh * 0.5f), 4.0f * s,
                            IM_COL32(246, 148, 28, (int)(120 + 135 * pulse)));
        char ver[96];
        std::snprintf(ver, sizeof(ver), "v%s  ·  SOLO / OFFLINE", ZM_VERSION);
        draw_text_right(dl, fs, 16.0f * s, W - margin, by + bh + 8.0f * s, kColDust, ver);
        char mode_line[128];
        std::snprintf(mode_line, sizeof(mode_line), "MODE  ·  %s", upper_copy(game_modes::at(mode_).name.c_str()).c_str());
        draw_text_right(dl, fs, 16.0f * s, W - margin, by + bh + 29.0f * s, kColAmberDim, mode_line);
    }

    /* ---------------- map list ---------------- */
    if (input_ok) {
        if (ImGui::IsKeyPressed(ImGuiKey_UpArrow, true)) {
            selected_ = (selected_ + kMapCount - 1) % kMapCount;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_DownArrow, true)) {
            selected_ = (selected_ + 1) % kMapCount;
        }
    }
    int launch_index = -1;
    for (int i = 0; i < kMapCount; ++i) {
        const float y = list_top + (float)i * (row_h + row_gap);
        ImGui::SetCursorScreenPos(ImVec2(margin, y));
        ImGui::PushID(i);
        ImGui::InvisibleButton("##map_row", ImVec2(left_w, row_h));
        const bool hovered = ImGui::IsItemHovered();
        const bool clicked = ImGui::IsItemClicked(0);
        const bool dbl = hovered && ImGui::IsMouseDoubleClicked(0);
        ImGui::PopID();
        if (input_ok && hovered && mouse_moved_) {
            selected_ = i;
        }
        if (input_ok && clicked) {
            selected_ = i;
        }
        if (can_play && dbl) {
            launch_index = i;
        }
        const bool sel = (i == selected_);
        const std::string name_up = upper_copy(kMaps[i].name);
        if (sel) {
            add_parallelogram(dl, margin - 4.0f * s, y, left_w + 8.0f * s, row_h, skew, kColAmber);
            add_parallelogram(dl, margin - 4.0f * s, y + row_h - 3.0f * s, left_w + 8.0f * s, 3.0f * s,
                              skew, kColEmber);
            draw_text(dl, fs, 15.0f * s, margin + 18.0f * s, y + row_h * 0.5f - 8.0f * s, kColInk,
                      ">>");
            draw_text(dl, fu, 24.0f * s, margin + 44.0f * s, y + row_h * 0.5f - 13.0f * s, kColInk,
                      name_up.c_str());
            draw_text_right(dl, fs, 14.0f * s, margin + left_w - 26.0f * s,
                            y + row_h * 0.5f - 7.0f * s, kColEmberDeep, kMaps[i].tag);
        } else {
            if (hovered) {
                add_parallelogram(dl, margin - 4.0f * s, y, left_w + 8.0f * s, row_h, skew,
                                  IM_COL32(120, 56, 18, 90));
            } else {
                dl->AddRectFilled(ImVec2(margin - 4.0f * s, y + row_h - 1.0f * s),
                                  ImVec2(margin + left_w + 4.0f * s, y + row_h),
                                  IM_COL32(70, 50, 34, 110));
            }
            char idx[8];
            std::snprintf(idx, sizeof(idx), "%02d", i + 1);
            draw_text(dl, fs, 15.0f * s, margin + 12.0f * s, y + row_h * 0.5f - 8.0f * s,
                      hovered ? kColAmber : kColFaint, idx);
            draw_text(dl, fu, 24.0f * s, margin + 44.0f * s, y + row_h * 0.5f - 13.0f * s,
                      hovered ? kColAmberHi : kColParchment, name_up.c_str());
            draw_text_right(dl, fs, 14.0f * s, margin + left_w - 12.0f * s,
                            y + row_h * 0.5f - 7.0f * s, kColFaint, kMaps[i].tag);
        }
    }

    /* ---------------- mission card (selected map) ---------------- */
    const float card_top = list_top - 10.0f * s;
    const float card_bottom = H - margin - 22.0f * s;
    const float pad = 24.0f * s;
    const float px = right_x + pad;
    const float pw = right_w - 2.0f * pad;
    {
        dl->AddRectFilled(ImVec2(right_x + 8.0f * s, card_top + 8.0f * s),
                          ImVec2(right_x + right_w + 8.0f * s, card_bottom + 8.0f * s),
                          IM_COL32(0, 0, 0, 120));
        dl->AddRectFilled(ImVec2(right_x, card_top), ImVec2(right_x + right_w, card_bottom),
                          kColCard);
        dl->AddRect(ImVec2(right_x, card_top), ImVec2(right_x + right_w, card_bottom), kColLine,
                    0.0f, 0, 1.0f);
        /* Amber corner brackets: BO1 HUD-flavoured frame. */
        const float bl = 16.0f * s;
        dl->AddRectFilled(ImVec2(right_x, card_top), ImVec2(right_x + bl, card_top + 3.0f * s), kColAmber);
        dl->AddRectFilled(ImVec2(right_x, card_top), ImVec2(right_x + 3.0f * s, card_top + bl), kColAmber);
        dl->AddRectFilled(ImVec2(right_x + right_w - bl, card_bottom - 3.0f * s),
                          ImVec2(right_x + right_w, card_bottom), kColAmber);
        dl->AddRectFilled(ImVec2(right_x + right_w - 3.0f * s, card_bottom - bl),
                          ImVec2(right_x + right_w, card_bottom), kColAmber);
        /* Faint giant index watermark. */
        char big[8];
        std::snprintf(big, sizeof(big), "%02d", selected_ + 1);
        const float wm_size = 150.0f * s;
        const float wm_w = text_w(ft, wm_size, big);
        draw_text(dl, ft, wm_size, right_x + right_w - wm_w - 10.0f * s,
                  card_bottom - wm_size * 0.92f, IM_COL32(246, 148, 28, 16), big);
    }
    const LobbyMenu::MapEntry &sel = kMaps[selected_];
    float y = card_top + 20.0f * s;
    {
        /* Tag ribbon. */
        const std::string tag_up = upper_copy(sel.tag);
        const float tw = text_w(fs, 15.0f * s, tag_up.c_str()) + 24.0f * s;
        add_parallelogram(dl, px, y, tw, 25.0f * s, 6.0f * s, kColEmber);
        draw_text(dl, fs, 15.0f * s, px + 13.0f * s, y + 4.0f * s, kColBone, tag_up.c_str());
        y += 38.0f * s;
    }
    {
        const std::string name_up = upper_copy(sel.name);
        float title_size = 40.0f * s;
        while (title_size > 22.0f * s && text_w(ft, title_size, name_up.c_str()) > pw) {
            title_size -= 1.0f * s;
        }
        draw_text(dl, ft, title_size, px + 2.5f * s, y + 3.0f * s, IM_COL32(0, 0, 0, 200),
                  name_up.c_str());
        draw_text(dl, ft, title_size, px, y, kColBone, name_up.c_str());
        y += title_size + 12.0f * s;
    }
    dl->AddLine(ImVec2(px, y), ImVec2(px + pw, y), kColLine, 1.0f);
    dl->AddRectFilled(ImVec2(px, y - 1.0f * s), ImVec2(px + 46.0f * s, y + 1.0f * s), kColAmber);
    y += 12.0f * s;
    y += draw_wrapped(dl, fu, 21.0f * s, px, y, pw, 28.0f * s, kColParchment, sel.desc);
    y += 10.0f * s;

    /* Game mode block. */
    dl->AddLine(ImVec2(px, y), ImVec2(px + pw, y), IM_COL32(60, 42, 28, 255), 1.0f);
    y += 14.0f * s;
    {
        const int mode_n = game_modes::count() > 0 ? game_modes::count() : 1;
        if (mode_ < 0 || mode_ >= mode_n) {
            mode_ = 0;
        }
        char lbl[64];
        std::snprintf(lbl, sizeof(lbl), "GAME MODE   ·   %d / %d", mode_ + 1, mode_n);
        draw_text(dl, fs, 14.0f * s, px, y, kColAmberDim, lbl);
        y += 20.0f * s;
        const float arrow_w = 30.0f * s;
        const float arrow_h = 31.0f * s;
        const float arrow_y = y - 4.0f * s;
        bool prev_clk = false;
        bool next_clk = false;
        if (input_ok && mode_n > 1) {
            ImGui::SetCursorScreenPos(ImVec2(px, arrow_y));
            ImGui::PushID("mode_prev");
            prev_clk = ImGui::InvisibleButton("##prev", ImVec2(arrow_w, arrow_h));
            const bool hov = ImGui::IsItemHovered();
            ImGui::PopID();
            add_parallelogram(dl, px, arrow_y, arrow_w, arrow_h, 5.0f * s, hov ? kColAmber : kColCardHi);
            stroke_parallelogram(dl, px, arrow_y, arrow_w, arrow_h, 5.0f * s, hov ? kColAmberHi : kColLine, 1.0f);
            draw_text(dl, ft, 21.0f * s, px + 10.0f * s, arrow_y + 2.0f * s, hov ? kColInk : kColAmber, "<");

            ImGui::SetCursorScreenPos(ImVec2(px + pw - arrow_w - 6.0f * s, arrow_y));
            ImGui::PushID("mode_next");
            next_clk = ImGui::InvisibleButton("##next", ImVec2(arrow_w, arrow_h));
            const bool hov2 = ImGui::IsItemHovered();
            ImGui::PopID();
            add_parallelogram(dl, px + pw - arrow_w - 6.0f * s, arrow_y, arrow_w, arrow_h, 5.0f * s, hov2 ? kColAmber : kColCardHi);
            stroke_parallelogram(dl, px + pw - arrow_w - 6.0f * s, arrow_y, arrow_w, arrow_h, 5.0f * s, hov2 ? kColAmberHi : kColLine, 1.0f);
            draw_text(dl, ft, 21.0f * s, px + pw - arrow_w + 2.0f * s, arrow_y + 2.0f * s, hov2 ? kColInk : kColAmber, ">");
        }
        if (input_ok && (prev_clk || ImGui::IsKeyPressed(ImGuiKey_LeftArrow, true))) {
            mode_ = (mode_ + mode_n - 1) % mode_n;
        }
        if (input_ok && (next_clk || ImGui::IsKeyPressed(ImGuiKey_RightArrow, true))) {
            mode_ = (mode_ + 1) % mode_n;
        }
        const GameModeInfo &gm = game_modes::at(mode_);
        const std::string mode_up = upper_copy(gm.name.c_str());
        float msize = 25.0f * s;
        const float inset = mode_n > 1 ? arrow_w + 12.0f * s : 0.0f;
        const float maxw = pw - 2.0f * inset;
        while (msize > 14.0f * s && text_w(fu, msize, mode_up.c_str()) > maxw) {
            msize -= 1.0f * s;
        }
        draw_text(dl, fu, msize, px + inset, y, kColAmber, mode_up.c_str());
        y += 38.0f * s;
        y += draw_wrapped(dl, fs, 17.0f * s, px, y, pw, 22.0f * s, kColDust, gm.description.c_str());
        y += 10.0f * s;
    }
    draw_text(dl, fs, 14.0f * s, px, y, kColAmberDim, "SQUAD");
    y += 19.0f * s;
    draw_text(dl, fu, 21.0f * s, px, y, kColParchment, "1  ·  SOLO / OFFLINE");

    /* Buttons anchored to the card bottom. */
    const float small_h = 38.0f * s;
    const float small_y = card_bottom - pad - small_h;
    const float play_h = 64.0f * s;
    const float play_y = small_y - 14.0f * s - play_h;
    ImGui::SetCursorScreenPos(ImVec2(px - 4.0f * s, play_y));
    ImGui::PushID("lobby_play");
    const bool play_clicked = ImGui::InvisibleButton("##play", ImVec2(pw + 8.0f * s, play_h));
    const bool play_hover = ImGui::IsItemHovered();
    ImGui::PopID();
    if (can_play && play_clicked) {
        launch_index = selected_;
    }
    {
        const float bx = px - 16.0f * s;
        const float bw = pw + 16.0f * s;
        const float sk = 16.0f * s;
        if (!can_play) {
            add_parallelogram(dl, bx, play_y, bw, play_h, sk, IM_COL32(76, 44, 16, 255));
            const char *lbl = "STARTING...";
            draw_text(dl, fs, 18.0f * s, px + (pw - text_w(fs, 18.0f * s, lbl)) * 0.5f,
                      play_y + play_h * 0.5f - 9.0f * s, kColDust, lbl);
        } else {
            if (play_hover) {
                add_parallelogram(dl, bx, play_y, bw, play_h, sk, kColAmberHi);
                stroke_parallelogram(dl, bx - 3.0f * s, play_y - 3.0f * s, bw + 6.0f * s,
                                     play_h + 6.0f * s, sk, IM_COL32(255, 236, 200, 200), 1.5f * s);
            } else {
                add_parallelogram(dl, bx, play_y, bw, play_h, sk, kColAmber);
            }
            add_parallelogram(dl, bx, play_y + play_h - 4.0f * s, bw, 4.0f * s, sk, kColEmber);
            const char *lbl = "PLAY";
            const float lw = text_w(ft, 36.0f * s, lbl);
            draw_text(dl, ft, 36.0f * s, px + (pw - lw) * 0.5f + 2.0f * s,
                      play_y + play_h * 0.5f - 21.0f * s, IM_COL32(0, 0, 0, 150), lbl);
            draw_text(dl, ft, 36.0f * s, px + (pw - lw) * 0.5f,
                      play_y + play_h * 0.5f - 23.0f * s, kColInk, lbl);
            /* Little arrow chevron right of the label. */
            const float ax = px + (pw + lw) * 0.5f + 12.0f * s;
            const float ay = play_y + play_h * 0.5f;
            dl->AddTriangleFilled(ImVec2(ax, ay - 8.0f * s), ImVec2(ax, ay + 8.0f * s),
                                  ImVec2(ax + 13.0f * s, ay), kColInk);
        }
    }
    auto small_button = [&](float bx, float bw, const char *label, ImU32 hover_col) -> bool {
        ImGui::SetCursorScreenPos(ImVec2(bx, small_y));
        ImGui::PushID(label);
        const bool clicked = ImGui::InvisibleButton("##btn", ImVec2(bw, small_h));
        const bool hov = ImGui::IsItemHovered();
        ImGui::PopID();
        add_parallelogram(dl, bx, small_y, bw, small_h, 6.0f * s, hov ? kColCardHi : kColCard);
        stroke_parallelogram(dl, bx, small_y, bw, small_h, 6.0f * s, hov ? hover_col : kColLine, 1.0f);
        draw_text(dl, fs, 16.0f * s, bx + (bw - text_w(fs, 16.0f * s, label)) * 0.5f + 3.0f * s,
                  small_y + small_h * 0.5f - 8.0f * s, hov ? kColBone : kColParchment, label);
        return clicked;
    };
    const float btn_gap = 10.0f * s;
    const float half = (pw - btn_gap) * 0.5f;
    const bool cheat_clicked = small_button(px, half, "CHEAT MENU", kColAmber);
    const bool quit_clicked = small_button(px + half + btn_gap, half, "QUIT GAME", kColEmber);
    if (input_ok && cheat_clicked) {
        open_mod_menu = true;
    }
    if (input_ok && quit_clicked) {
        quit_game = true;
    }

    /* ---------------- footer ---------------- */
    {
        const char *hint = "UP / DOWN  MAP      LEFT / RIGHT  MODE      ENTER  PLAY      MOUSE  CLICK";
        const float hw = text_w(fs, 16.0f * s, hint);
        draw_text(dl, fs, 16.0f * s, (W - hw) * 0.5f, H - 30.0f * s - 10.0f * s, kColDust, hint);
        char left[96];
        std::snprintf(left, sizeof(left), "BLACK OPS ZOMBIES  ·  v%s  ·  %s", ZM_VERSION,
                      phase_ == kBoot ? "BOOTING" : "READY");
        draw_text(dl, fs, 14.0f * s, margin, H - 38.0f * s, kColFaint, left);
    }

    if (can_play && launch_index < 0 &&
        (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter))) {
        launch_index = selected_;
    }
    if (launch_index >= 0 && can_play) {
        launch_map(bridge, launch_index);
    }

    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
}
