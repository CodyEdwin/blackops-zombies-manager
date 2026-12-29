/*
 * chams.hpp - Model recolouring ("chams") support for the D3D9 draw hook.
 *
 * BO1 draws zombies as skinned meshes made of many small indexed draws that
 * all sample one shared character atlas texture. World props (carpets,
 * handrails, ...) can produce a similar pattern, so the detector combines
 * three filters before it trusts a texture:
 *
 *   1. Gameplay gate: learning only runs while the world snapshot is valid,
 *      at least one zombie exists, and the mod menu is closed. That keeps
 *      frontend, loading and pause screens from teaching the detector junk.
 *   2. Draw signature: a frame counts as "qualified" for a texture when at
 *      least kMinSmallDraws of its draws are small stride-32 draws (prims <=
 *      1200, vertices <= 4000) AND those make up at least kMinRatioPct of the
 *      texture's draws. On live captures the zombie atlas produced 130-210
 *      such draws per frame while prop textures peaked below 90.
 *   3. Confirmation: the texture has to qualify on kConfirmFrames in a row
 *      before it is learned, so a single odd frame cannot stick.
 *
 * Learned textures stay in is_target() for the rest of the session; the
 * draw hook then swaps in a flat-colour texture and, when "through walls"
 * is enabled, draws a depth-test-off pass in the hidden colour first and a
 * normal depth-tested pass in the visible colour second.
 */
#ifndef ZM_CHAMS_HPP
#define ZM_CHAMS_HPP

#include <windows.h>
#include <d3d9.h>
#include <stddef.h>

namespace chams {

int color_count();
const char *color_name(int index);

/* Update the active configuration (called from the overlay every frame). */
void configure(bool enabled, int color_index, bool through_walls);
bool enabled();
bool through_walls();
D3DCOLOR visible_color();
D3DCOLOR hidden_color();

/* Gameplay gate: true while a live match is running (world snapshot valid,
 * zombies present, mod menu closed). Learning is paused when false. */
void set_gameplay(bool active);
bool gameplay();

/* Record one DrawIndexedPrimitive call (called from the D3D9 hook). */
void observe_draw(const void *texture, unsigned stride, unsigned vertices, unsigned prims);
/* End-of-frame learning step (called once per Present). */
void end_frame();
/* True once the texture has been learned as a character model atlas. */
bool is_target(const void *texture);
/* Number of learned character textures and read access for diagnostics. */
int learned_count();
const void *learned_texture(int index);
/* Forget learned textures and per-frame counters (device reset). */
void reset();

/* Diagnostics: one line describing the top candidate textures of the last
 * rendered frame (small32 draw count, total draws, qualified, learned). */
void describe_candidates(char *buf, size_t size);

} /* namespace chams */

#endif /* ZM_CHAMS_HPP */
