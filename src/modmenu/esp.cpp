/*
 * esp.cpp - Dear ImGui background-list ESP / HUD drawing.
 *
 * Projection mirrors GameWorld::world_to_screen (camera basis rows + refdef
 * FOV tangents). Boxes are drawn around each zombie's feet/head projection
 * with the lobby-style red accent, optional name/health/health bar/distance,
 * bottom-centre snaplines, a compact radar, custom crosshair and the aimbot
 * FOV ring. Everything is drawn through the background draw list so it works
 * while the lobby is open or closed.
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
constexpr ImU32 kCrossColor = IM_COL32(70, 255, 120, 230);

/* One unit in Black Ops is roughly one inch; show distances in metres. */
constexpr float kUnitsToMeters = 0.0254f;
/* Radar range in world units (about 38 m). */
constexpr float kRadarRange = 1500.0f;

void text_with_shadow(ImDrawList *dl, const ImVec2 &pos, ImU32 color, const char *text)
{
    dl->AddText(ImVec2(pos.x + 1.0f, pos.y + 1.0f), kEspShadow, text);
    dl->AddText(pos, color, text);
}

void draw_crosshair(ImDrawList *dl, float screen_w, float screen_h, float scale)
{
    const float cx = screen_w * 0.5f;
    const float cy = screen_h * 0.5f;
    const float gap = 4.0f * scale;
    const float len = 9.0f * scale;
    const float th = 2.0f * scale;
    auto tick = [&](float x0, float y0, float x1, float y1) {
        dl->AddLine(ImVec2(x0, y0), ImVec2(x1, y1), kEspShadow, th + 2.0f * scale);
        dl->AddLine(ImVec2(x0, y0), ImVec2(x1, y1), kCrossColor, th);
    };
    tick(cx - gap - len, cy, cx - gap, cy);
    tick(cx + gap, cy, cx + gap + len, cy);
    tick(cx, cy - gap - len, cx, cy - gap);
    tick(cx, cy + gap, cx, cy + gap + len);
    dl->AddCircleFilled(ImVec2(cx, cy), 1.3f * scale, kCrossColor, 8);
}

void draw_radar(ImDrawList *dl, const WorldState &world, float screen_w, float scale)
{
    const float radius = 78.0f * scale;
    const ImVec2 center(screen_w - radius - 24.0f * scale, radius + 24.0f * scale);

    dl->AddCircleFilled(center, radius, IM_COL32(0, 0, 0, 115), 48);
    dl->AddCircle(center, radius, IM_COL32(210, 40, 42, 205), 48, 1.6f * scale);
    dl->AddCircle(center, radius * 0.5f, IM_COL32(255, 255, 255, 38), 36, 1.0f);
    dl->AddLine(ImVec2(center.x - radius, center.y), ImVec2(center.x + radius, center.y),
                IM_COL32(255, 255, 255, 32), 1.0f);
    dl->AddLine(ImVec2(center.x, center.y - radius), ImVec2(center.x, center.y + radius),
                IM_COL32(255, 255, 255, 32), 1.0f);
    /* Player marker: triangle pointing up (camera forward is up). */
    dl->AddTriangleFilled(ImVec2(center.x, center.y - 6.0f * scale),
                          ImVec2(center.x - 4.2f * scale, center.y + 5.0f * scale),
                          ImVec2(center.x + 4.2f * scale, center.y + 5.0f * scale),
                          IM_COL32(255, 255, 255, 235));

    /* Horizontal forward/right unit vectors so the radar is rotation-stable
     * regardless of camera pitch. */
    float fx = world.forward.x;
    float fy = world.forward.y;
    float fl = std::sqrt(fx * fx + fy * fy);
    if (fl < 1.0e-4f) {
        fx = 1.0f;
        fy = 0.0f;
    } else {
        fx /= fl;
        fy /= fl;
    }
    float rx = world.right.x;
    float ry = world.right.y;
    float rl = std::sqrt(rx * rx + ry * ry);
    if (rl < 1.0e-4f) {
        rx = 0.0f;
        ry = 1.0f;
    } else {
        rx /= rl;
        ry /= rl;
    }

    for (const ZombieInfo &z : world.zombies) {
        const Vec3 body = GameWorld::zombie_aim_point(z, false);
        const float dx = body.x - world.eye.x;
        const float dy = body.y - world.eye.y;
        const float fwd = dx * fx + dy * fy;
        const float rgt = dx * rx + dy * ry;
        const float planar = std::sqrt(fwd * fwd + rgt * rgt);
        if (planar > kRadarRange) {
            continue;
        }
        const ImVec2 p(center.x + (rgt / kRadarRange) * radius,
                       center.y - (fwd / kRadarRange) * radius);
        dl->AddCircleFilled(p, 4.8f * scale, IM_COL32(0, 0, 0, 205), 10);
        dl->AddCircleFilled(p, 3.2f * scale, kEspRed, 10);
    }
}

} /* namespace */

void Esp::draw(const WorldState &world, const ZMConfig &cfg) const
{
    const ImGuiIO &io = ImGui::GetIO();
    const float screen_w = io.DisplaySize.x;
    const float screen_h = io.DisplaySize.y;
    const float scale = (float)cfg.overlay_scale;
    ImDrawList *dl = ImGui::GetBackgroundDrawList();

    if (cfg.esp_enabled && world.valid) {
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

            /* Name and numeric health are stacked above the box. */
            float cursor_top = top - 4.0f * scale;
            char label[64];
            if (cfg.esp_names) {
                const float box_height = z.head.z - z.feet.z;
                const char *name = (box_height > 0.0f && box_height < 46.0f) ? "Crawler" : "Zombie";
                const ImVec2 size = ImGui::CalcTextSize(name);
                cursor_top -= size.y;
                text_with_shadow(dl, ImVec2(cx - size.x * 0.5f, cursor_top), kEspText, name);
                cursor_top -= 1.0f * scale;
            }
            if (cfg.esp_health) {
                std::snprintf(label, sizeof(label), "%d HP", z.health);
                const ImVec2 size = ImGui::CalcTextSize(label);
                cursor_top -= size.y;
                text_with_shadow(dl, ImVec2(cx - size.x * 0.5f, cursor_top), kEspText, label);
            }
            if (cfg.esp_distance) {
                std::snprintf(label, sizeof(label), "%.0fm", z.distance * kUnitsToMeters);
                const ImVec2 size = ImGui::CalcTextSize(label);
                text_with_shadow(dl, ImVec2(cx - size.x * 0.5f, bottom + 3.0f * scale),
                                 kEspText, label);
            }
            /* Vertical health bar to the right of the box. */
            if (cfg.esp_health_bars && z.max_health > 0) {
                float frac = (float)z.health / (float)z.max_health;
                frac = frac < 0.0f ? 0.0f : (frac > 1.0f ? 1.0f : frac);
                const float bx = right + 5.0f * scale;
                const float bw = 4.0f * scale;
                dl->AddRectFilled(ImVec2(bx - 1.0f, top - 1.0f),
                                  ImVec2(bx + bw + 1.0f, bottom + 1.0f),
                                  IM_COL32(0, 0, 0, 190));
                const float fill_top = bottom - (bottom - top) * frac;
                dl->AddRectFilled(ImVec2(bx, fill_top), ImVec2(bx + bw, bottom), kEspRed);
            }
        }
        if (font != nullptr) {
            ImGui::PopFont();
        }
    }

    /* Aim-assist FOV ring around the crosshair (optional). */
    if (cfg.aimbot_enabled && cfg.esp_fov_circle) {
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

    if (cfg.esp_crosshair) {
        draw_crosshair(dl, screen_w, screen_h, scale);
    }

    if (cfg.esp_radar && world.valid) {
        draw_radar(dl, world, screen_w, scale);
    }
}
