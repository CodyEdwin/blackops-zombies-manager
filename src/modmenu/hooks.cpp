/*
 * hooks.cpp - D3D9 hooks for the overlay (IAT -> CreateDevice -> vtable).
 *
 * Instead of creating a throwaway device (which can race the game's own D3D9
 * startup under Wine), we patch the game's import address table entry for
 * Direct3DCreate9:
 *
 *   1. BlackOps.exe imports Direct3DCreate9 from d3d9.dll.
 *   2. Our wrapper calls the real Direct3DCreate9, then swaps the returned
 *      IDirect3D9 object's vtable pointer for a private copy whose CreateDevice
 *      entry is our hook.
 *   3. When the game creates its device, we patch that device's vtable entries
 *      for Reset (16) and Present (17) in place.
 *
 * This touches no D3D code until the game itself asks for it and therefore
 * works reliably when the DLL is injected right after process start.
 */
#include "hooks.hpp"

#include "log.hpp"
#include "overlay.hpp"

#include <cstdint>
#include <cstring>

namespace hooks {

PresentFn g_original_present = nullptr;
ResetFn g_original_reset = nullptr;

namespace {

using Create9Fn = IDirect3D9 *(WINAPI *)(UINT);
using CreateDeviceFn = HRESULT (WINAPI *)(IDirect3D9 *, UINT, D3DDEVTYPE, HWND, DWORD,
                                          D3DPRESENT_PARAMETERS *, IDirect3DDevice9 **);
using SwapPresentFn = HRESULT (WINAPI *)(IDirect3DSwapChain9 *, const RECT *, const RECT *,
                                          HWND, const RGNDATA *, DWORD);

Create9Fn g_original_create9 = nullptr;
CreateDeviceFn g_original_create_device = nullptr;
SwapPresentFn g_original_swapchain_present = nullptr;
IDirect3DDevice9 *g_captured_device = nullptr;
DWORD *g_iat_entry = nullptr;
DWORD g_iat_original = 0;
void *g_d3d9_vtable[24] = {};
bool g_installed = false;
bool g_device_logged = false;

HRESULT WINAPI hook_reset(IDirect3DDevice9 *device, D3DPRESENT_PARAMETERS *params);
HRESULT WINAPI hook_present(IDirect3DDevice9 *device, const RECT *src, const RECT *dst,
                            HWND override_window, const RGNDATA *dirty);
HRESULT WINAPI hook_swapchain_present(IDirect3DSwapChain9 *swapchain, const RECT *src,
                                      const RECT *dst, HWND override_window,
                                      const RGNDATA *dirty, DWORD flags);

/* Replace one vtable entry after making its page writable. */
bool patch_vtable_entry(void **slot, void *replacement, const char *label)
{
    DWORD old_protect = 0;
    if (!VirtualProtect(slot, sizeof(void *), PAGE_EXECUTE_READWRITE, &old_protect)) {
        ZM_LOG_ERROR("VirtualProtect(%s) failed: %lu", label, (unsigned long)GetLastError());
        return false;
    }
    *slot = replacement;
    DWORD ignored = 0;
    VirtualProtect(slot, sizeof(void *), old_protect, &ignored);
    FlushInstructionCache(GetCurrentProcess(), slot, sizeof(void *));
    return true;
}

bool patch_device_vtable(IDirect3DDevice9 *device)
{
    if (device == nullptr) {
        return false;
    }
    void **vtbl = *reinterpret_cast<void ***>(device);
    if (vtbl == nullptr) {
        ZM_LOG_ERROR("CreateDevice returned a device with a null vtable");
        return false;
    }
    enum { kResetIndex = 16, kPresentIndex = 17 };
    g_original_reset = reinterpret_cast<ResetFn>(vtbl[kResetIndex]);
    g_original_present = reinterpret_cast<PresentFn>(vtbl[kPresentIndex]);
    if (g_original_reset == nullptr || g_original_present == nullptr) {
        ZM_LOG_ERROR("Device vtable Reset/Present entries are null");
        return false;
    }

    uintptr_t page = reinterpret_cast<uintptr_t>(&vtbl[kResetIndex]) & ~(uintptr_t)0xFFF;
    SIZE_T span = ((reinterpret_cast<uintptr_t>(&vtbl[kPresentIndex]) + sizeof(void *)) - page + 0xFFF) & ~(SIZE_T)0xFFF;
    DWORD old_protect = 0;
    if (!VirtualProtect(reinterpret_cast<void *>(page), span, PAGE_EXECUTE_READWRITE, &old_protect)) {
        ZM_LOG_ERROR("VirtualProtect(device vtable) failed: %lu", (unsigned long)GetLastError());
        return false;
    }
    vtbl[kResetIndex] = reinterpret_cast<void *>(&hook_reset);
    vtbl[kPresentIndex] = reinterpret_cast<void *>(&hook_present);
    DWORD ignored = 0;
    VirtualProtect(reinterpret_cast<void *>(page), span, old_protect, &ignored);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<LPCVOID>(page), span);
    ZM_LOG_INFO("D3D9 device hooked: vtable=%p Present=%p Reset=%p (original Present=%p Reset=%p)",
                (void *)vtbl, (void *)&hook_present, (void *)&hook_reset,
                (void *)g_original_present, (void *)g_original_reset);
    return true;
}

HRESULT WINAPI hook_create_device(IDirect3D9 *self, UINT adapter, D3DDEVTYPE device_type,
                                  HWND focus_window, DWORD behavior_flags,
                                  D3DPRESENT_PARAMETERS *present_params,
                                  IDirect3DDevice9 **returned_device)
{
    if (g_original_create_device == nullptr) {
        ZM_LOG_ERROR("CreateDevice hook called before original was captured");
        return D3DERR_INVALIDCALL;
    }
    HRESULT hr = g_original_create_device(self, adapter, device_type, focus_window,
                                          behavior_flags, present_params, returned_device);
    if (SUCCEEDED(hr) && returned_device != nullptr && *returned_device != nullptr) {
        if (!g_device_logged) {
            g_device_logged = true;
            ZM_LOG_INFO("Game created IDirect3DDevice9: adapter=%u type=%d hwnd=%p flags=0x%lx",
                        adapter, (int)device_type, (void *)focus_window,
                        (unsigned long)behavior_flags);
        }
        g_captured_device = *returned_device;
        patch_device_vtable(*returned_device);

        /* Black Ops may present through its default swap chain instead of
         * IDirect3DDevice9::Present. Hook IDirect3DSwapChain9::Present too so
         * whichever path the game uses drives the overlay. */
        IDirect3DSwapChain9 *swapchain = nullptr;
        if (SUCCEEDED((*returned_device)->GetSwapChain(0, &swapchain)) && swapchain != nullptr) {
            void **sc_vtable = *reinterpret_cast<void ***>(swapchain);
            if (sc_vtable != nullptr) {
                g_original_swapchain_present = reinterpret_cast<SwapPresentFn>(sc_vtable[3]);
                if (patch_vtable_entry(&sc_vtable[3],
                                       reinterpret_cast<void *>(&hook_swapchain_present),
                                       "swapchain Present")) {
                    ZM_LOG_INFO("IDirect3DSwapChain9::Present hooked: swapchain=%p original=%p",
                                (void *)swapchain, (void *)g_original_swapchain_present);
                }
            }
            swapchain->Release();
        } else {
            ZM_LOG_WARN("GetSwapChain(0) failed; only device Present is hooked");
        }
    } else {
        ZM_LOG_WARN("CreateDevice returned 0x%08lx (adapter=%u, windowed=%d)",
                    (unsigned long)hr, adapter,
                    present_params != nullptr ? (int)present_params->Windowed : -1);
    }
    return hr;
}

IDirect3D9 *WINAPI hook_direct3d_create9(UINT sdk_version)
{
    if (g_original_create9 == nullptr) {
        ZM_LOG_ERROR("Direct3DCreate9 hook called before original was captured");
        return nullptr;
    }
    IDirect3D9 *d3d = g_original_create9(sdk_version);
    ZM_LOG_INFO("Direct3DCreate9 hooked (sdk=0x%x, result=%p)", sdk_version, (void *)d3d);
    if (d3d == nullptr) {
        return nullptr;
    }

    void **original_vtable = *reinterpret_cast<void ***>(d3d);
    if (original_vtable != nullptr) {
        /* Copy enough entries to cover IDirect3D9 (CreateDevice is index 16). */
        std::memcpy(g_d3d9_vtable, original_vtable, sizeof(g_d3d9_vtable));
        g_original_create_device = reinterpret_cast<CreateDeviceFn>(g_d3d9_vtable[16]);
        g_d3d9_vtable[16] = reinterpret_cast<void *>(&hook_create_device);

        DWORD old_protect = 0;
        if (VirtualProtect(d3d, sizeof(void *), PAGE_READWRITE, &old_protect)) {
            *reinterpret_cast<void ***>(d3d) = g_d3d9_vtable;
            DWORD ignored = 0;
            VirtualProtect(d3d, sizeof(void *), old_protect, &ignored);
        } else {
            ZM_LOG_ERROR("Could not swap IDirect3D9 vtable pointer: %lu",
                         (unsigned long)GetLastError());
        }
    }
    return d3d;
}

/* Patch the Direct3DCreate9 entry in BlackOps.exe's import address table. */
bool patch_iat()
{
    uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    if (base == 0) {
        ZM_LOG_ERROR("Main module base is null");
        return false;
    }
    auto *dos = reinterpret_cast<const IMAGE_DOS_HEADER *>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0) {
        ZM_LOG_ERROR("Invalid DOS header in main module");
        return false;
    }
    auto *nt = reinterpret_cast<const IMAGE_NT_HEADERS32 *>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) {
        ZM_LOG_ERROR("Invalid PE header in main module");
        return false;
    }
    const IMAGE_DATA_DIRECTORY &import_dir =
        nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (import_dir.VirtualAddress == 0 || import_dir.Size == 0) {
        ZM_LOG_ERROR("Main module has no import directory");
        return false;
    }

    auto *desc = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR *>(base + import_dir.VirtualAddress);
    for (; desc->Name != 0; ++desc) {
        const char *dll_name = reinterpret_cast<const char *>(base + desc->Name);
        if (_stricmp(dll_name, "d3d9.dll") != 0) {
            continue;
        }
        auto *iat = reinterpret_cast<IMAGE_THUNK_DATA32 *>(base + desc->FirstThunk);
        auto *int_thunks = desc->OriginalFirstThunk != 0
                               ? reinterpret_cast<const IMAGE_THUNK_DATA32 *>(base + desc->OriginalFirstThunk)
                               : iat;
        for (size_t i = 0; int_thunks[i].u1.AddressOfData != 0; ++i) {
            if (IMAGE_SNAP_BY_ORDINAL32(int_thunks[i].u1.Ordinal)) {
                continue;
            }
            auto *import_name = reinterpret_cast<const IMAGE_IMPORT_BY_NAME *>(
                base + int_thunks[i].u1.AddressOfData);
            if (strcmp(reinterpret_cast<const char *>(import_name->Name), "Direct3DCreate9") != 0) {
                continue;
            }
            FARPROC current = reinterpret_cast<FARPROC>(iat[i].u1.Function);
            static_assert(sizeof(g_original_create9) == sizeof(current), "pointer size mismatch");
            std::memcpy(&g_original_create9, &current, sizeof(g_original_create9));
            g_iat_entry = reinterpret_cast<DWORD *>(&iat[i].u1.Function);
            g_iat_original = iat[i].u1.Function;

            DWORD old_protect = 0;
            if (!VirtualProtect(g_iat_entry, sizeof(DWORD), PAGE_READWRITE, &old_protect)) {
                ZM_LOG_ERROR("VirtualProtect(IAT) failed: %lu", (unsigned long)GetLastError());
                return false;
            }
            /* Store the hook address as a 32-bit function pointer value. */
            void *hook_ptr = reinterpret_cast<void *>(&hook_direct3d_create9);
            DWORD hook_value = 0;
            static_assert(sizeof(hook_value) == sizeof(hook_ptr), "pointer size mismatch");
            std::memcpy(&hook_value, &hook_ptr, sizeof(hook_value));
            iat[i].u1.Function = hook_value;
            DWORD ignored = 0;
            VirtualProtect(g_iat_entry, sizeof(DWORD), old_protect, &ignored);
            FlushInstructionCache(GetCurrentProcess(), g_iat_entry, sizeof(DWORD));
            ZM_LOG_INFO("IAT hooked: Direct3DCreate9 at %p (original=%p, hook=%p)",
                        (void *)g_iat_entry, (void *)current, hook_ptr);
            return true;
        }
    }
    ZM_LOG_ERROR("Direct3DCreate9 import not found in main module IAT");
    return false;
}

} /* namespace */

bool install()
{
    if (g_installed) {
        return true;
    }
    if (!patch_iat()) {
        return false;
    }
    g_installed = true;
    return true;
}

void uninstall()
{
    if (g_installed && g_iat_entry != nullptr) {
        DWORD old_protect = 0;
        if (VirtualProtect(g_iat_entry, sizeof(DWORD), PAGE_READWRITE, &old_protect)) {
            *g_iat_entry = g_iat_original;
            DWORD ignored = 0;
            VirtualProtect(g_iat_entry, sizeof(DWORD), old_protect, &ignored);
        }
    }
    g_installed = false;
}

namespace {

HRESULT WINAPI hook_present(IDirect3DDevice9 *device, const RECT *src, const RECT *dst,
                            HWND override_window, const RGNDATA *dirty)
{
    static bool logged_first = false;
    if (!logged_first) {
        logged_first = true;
        ZM_LOG_INFO("Present hook fired for the first time (device=%p, hwnd=%p)",
                    (void *)device, (void *)override_window);
    }
    overlay::on_present(device, src, dst, override_window, dirty);
    if (g_original_present != nullptr) {
        return g_original_present(device, src, dst, override_window, dirty);
    }
    return D3D_OK;
}

HRESULT WINAPI hook_reset(IDirect3DDevice9 *device, D3DPRESENT_PARAMETERS *params)
{
    overlay::on_reset_before(device);
    HRESULT hr = g_original_reset != nullptr ? g_original_reset(device, params)
                                             : D3DERR_INVALIDCALL;
    overlay::on_reset_after(device, hr);
    return hr;
}

HRESULT WINAPI hook_swapchain_present(IDirect3DSwapChain9 *swapchain, const RECT *src,
                                      const RECT *dst, HWND override_window,
                                      const RGNDATA *dirty, DWORD flags)
{
    static bool logged_first = false;
    if (!logged_first) {
        logged_first = true;
        ZM_LOG_INFO("SwapChain Present hook fired for the first time (swapchain=%p, hwnd=%p)",
                    (void *)swapchain, (void *)override_window);
    }
    overlay::on_present(g_captured_device, src, dst, override_window, dirty);
    if (g_original_swapchain_present != nullptr) {
        return g_original_swapchain_present(swapchain, src, dst, override_window, dirty, flags);
    }
    return D3D_OK;
}

} /* namespace */

bool installed()
{
    return g_installed;
}

} /* namespace hooks */
