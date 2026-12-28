/*
 * hooks.hpp - Direct3D 9 hook chain for the overlay.
 *
 * 1. BlackOps.exe's import address table entry for Direct3DCreate9 (d3d9.dll)
 *    is replaced with our wrapper before the game calls it.
 * 2. The wrapper calls the real Direct3DCreate9, copies the returned
 *    IDirect3D9 vtable and swaps CreateDevice (index 16) for our hook.
 * 3. When the game creates its device, we patch that device's vtable Reset
 *    (16) and Present (17) entries and the default swap chain's Present (3).
 *    Black Ops presents through IDirect3DSwapChain9::Present in practice.
 *
 * No dummy D3D device is created, so there is no race with the game's own
 * D3D9 startup under Wine.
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
