/*
 * hooks.hpp - D3D9 vtable hooks for the overlay.
 *
 * We create a tiny hidden D3D9 device once, read the shared
 * IDirect3DDevice9 vtable and replace Present (index 17) and Reset (index 16).
 * Because the vtable lives in d3d9.dll and is shared by every device, this
 * intercepts the game's device whether it was created before or after we were
 * injected. The dummy device is released immediately.
 */
#ifndef ZM_HOOKS_HPP
#define ZM_HOOKS_HPP

#include <windows.h>
#include <d3d9.h>

namespace hooks {

using PresentFn = HRESULT (WINAPI *)(IDirect3DDevice9 *, const RECT *, const RECT *,
                                     HWND, const RGNDATA *);
using ResetFn = HRESULT (WINAPI *)(IDirect3DDevice9 *, D3DPRESENT_PARAMETERS *);

/* Install the vtable patches. Returns true on success (idempotent).
 * Must NOT be called from DllMain; use the bootstrap worker thread. */
bool install();
void uninstall();

bool installed();

extern PresentFn g_original_present;
extern ResetFn g_original_reset;

} /* namespace hooks */

#endif /* ZM_HOOKS_HPP */
