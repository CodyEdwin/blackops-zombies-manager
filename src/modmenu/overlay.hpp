/*
 * overlay.hpp - In-game Dear ImGui overlay lifecycle and Present/Reset hooks.
 */
#ifndef ZM_OVERLAY_HPP
#define ZM_OVERLAY_HPP

#include <windows.h>
#include <d3d9.h>

namespace overlay {

/* Called from the D3D9 Present hook before the original Present is invoked. */
void on_present(IDirect3DDevice9 *device, const RECT *src, const RECT *dst,
                HWND override_window, const RGNDATA *dirty);

/* Called around the original Reset (device objects are invalidated/recreated). */
void on_reset_before(IDirect3DDevice9 *device);
void on_reset_after(IDirect3DDevice9 *device, HRESULT result);

/* Research diagnostics: log the current world snapshot (camera + each zombie's
 * world position) so a DrawIndexedPrimitive capture can be matched against it. */
void log_world_for_drawlog();
/* Research diagnostics: live zombie counts (alive in world snapshot, on screen). */
void debug_counts(int *alive, int *on_screen);

} /* namespace overlay */

#endif /* ZM_OVERLAY_HPP */
