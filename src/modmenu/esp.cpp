/*
 * esp.cpp - Dear ImGui background-list ESP drawing.
 *
 * Projection mirrors GameWorld::world_to_screen (camera basis rows + refdef
 * FOV tangents). Boxes are drawn around each zombie's feet/head projection
 * with the lobby-style red accent, optional health text, distance text and
 * bottom-centre snaplines.
 */
#include "esp.hpp"

#include "imgui.h"
#include "overlay_fonts.hpp"

#include <cmath>
#include <cstdio>

namespace {

constexpr ImU32 kEspRed = IM_COL32(226, 38, 40, 235);
constexpr ImU32 kEspShadow = IM_COL32(0, 0, 0, 200);
constexpr ImU32 kEspText = IM_COL32(255, 255, 255, 240);
constexpr ImU32 kEspRing = IM_COL32(226, 38, 40, 95);

/* One unit in Black Ops is roughly one inch; show distances in metres. */
constexpr float kUnitsToMeters = 0.0254f;

void text_with_shadow(ImDrawList *dl, const ImVec2 &pos, ImU32 color, const char *text)
{
    dl->AddText(ImVec2(pos.x + 1.0f, pos.y + 1.0f), kEspShadow, text);
    dl->AddText(pos, color, text);
}

} /* namespace */

void Esp::draw(const WorldState &world, const ZMConfig &cfg) const
{
    if (!world.valid) {
        return;
    }
    const ImGuiIO &io = ImGui::GetIO();
    const float screen_w = io.DisplaySize.x;
    const float screen_h = io.DisplaySize.y;
    const float scale = (float)cfg.overlay_scale;
    ImDrawList *dl = ImGui::GetBackgroundDrawList();

    if (cfg.esp_enabled) {
        ImFont *font = overlay::fonts().small;
        if (font != nullptr) {
            ImGui::PushFont(font);
        }
        for (const ZombieInfo &z : world.zombies) {
            if ((float)cfg.esp_max_distance > 0.0f && z.distance > cfg.esp_max_distance) {
                continue;
            }
            float feet_x = 0.0f;
            float feet_y = 0.0f;
            float head_x = 0.0f;
            float head_y = 0.0f;
            if (!project_to_screen(world, z.feet, feet_x, feet_y) ||
                !project_to_screen(world, z.head, head_x, head_y)) {
                continue; /* behind the camera */
            }
            const float top = head_y < feet_y ? head_y : feet_y;
            const float bottom = head_y < feet_y ? feet_y : head_y;
            float height = bottom - top;
            if (height < 6.0f * scale) {
                height = 6.0f * scale;
            }
            const float width = height * 0.5f;
            const float cx = (head_x + feet_x) * 0.5f;
            const float left = cx - width * 0.5f;
            const float right = cx + width * 0.5f;
            if (right < 0.0f || left > screen_w || bottom < 0.0f || top > screen_h) {
                continue; /* fully off-screen */
            }

            if (cfg.esp_snaplines) {
                const ImVec2 from(screen_w * 0.5f, screen_h);
                const ImVec2 to(cx, bottom);
                dl->AddLine(from, to, kEspShadow, 3.0f * scale);
                dl->AddLine(from, to, kEspRed, 1.2f * scale);
            }
            if (cfg.esp_boxes) {
                const ImVec2 p0(left - 1.0f, top - 1.0f);
                const ImVec2 p1(right + 1.0f, bottom + 1.0f);
                dl->AddRect(p0, p1, kEspShadow, 0.0f, 0, 3.0f * scale);
                dl->AddRect(ImVec2(left, top), ImVec2(right, bottom), kEspRed, 0.0f, 0,
                            1.6f * scale);
            }

            char label[64];
            if (cfg.esp_health) {
                std::snprintf(label, sizeof(label), "%d HP", z.health);
                const ImVec2 size = ImGui::CalcTextSize(label);
                text_with_shadow(dl, ImVec2(cx - size.x * 0.5f, top - size.y - 4.0f * scale),
                                 kEspText, label);
            }
            if (cfg.esp_distance) {
                std::snprintf(label, sizeof(label), "%.0fm", z.distance * kUnitsToMeters);
                const ImVec2 size = ImGui::CalcTextSize(label);
                text_with_shadow(dl, ImVec2(cx - size.x * 0.5f, bottom + 3.0f * scale),
                                 kEspText, label);
            }
        }
        if (font != nullptr) {
            ImGui::PopFont();
        }
    }

    /* Aim-assist FOV ring around the crosshair (drawn whenever aimbot is on)
     * so the active capture cone is visible without opening the menu. */
    if (cfg.aimbot_enabled) {
        const float half_rad = (float)cfg.aimbot_fov * 0.0174532925f;
        const float cx = screen_w * 0.5f;
        const float cy = screen_h * 0.5f;
        float radius = 0.0f;
        if (world.fov_x > 0.01f) {
            radius = cx * std::tan(half_rad) / world.fov_x;
        }
        if (radius > 2.0f && radius < screen_w) {
            dl->AddCircle(ImVec2(cx, cy), radius, kEspRing, 64, 1.2f * scale);
        }
    }
}
