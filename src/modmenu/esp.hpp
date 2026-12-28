/*
 * esp.hpp - Screen-space overlay markers for live zombies (solo/offline).
 */
#ifndef ZM_ESP_HPP
#define ZM_ESP_HPP

#include "config.hpp"
#include "world.hpp"

class Esp {
public:
    /* Draw ESP boxes/labels for every tracked zombie and, when the aimbot is
     * enabled, its FOV ring. Must be called between ImGui::NewFrame() and
     * ImGui::Render(). */
    void draw(const WorldState &world, const ZMConfig &cfg) const;
};

#endif /* ZM_ESP_HPP */
