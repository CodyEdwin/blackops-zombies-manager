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

#include "chams.hpp"
#include "log.hpp"
#include "overlay.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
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
using DrawIndexedFn = HRESULT (WINAPI *)(IDirect3DDevice9 *, D3DPRIMITIVETYPE, INT, UINT, UINT, UINT, UINT);
using DrawPrimitiveFn = HRESULT (WINAPI *)(IDirect3DDevice9 *, D3DPRIMITIVETYPE, UINT, UINT);
using DrawPrimitiveUpFn = HRESULT (WINAPI *)(IDirect3DDevice9 *, D3DPRIMITIVETYPE, UINT, const void *, UINT);
using DrawIndexedUpFn = HRESULT (WINAPI *)(IDirect3DDevice9 *, D3DPRIMITIVETYPE, UINT, UINT, UINT,
                                           const void *, D3DFORMAT, const void *, UINT);

DrawPrimitiveFn g_original_draw_primitive = nullptr;
DrawPrimitiveUpFn g_original_draw_primitive_up = nullptr;
DrawIndexedUpFn g_original_draw_indexed_up = nullptr;
bool g_drawstats = false;
unsigned long g_drawstats_frame = 0;
unsigned long g_drawstats_count[4] = {}; /* 0=DP 1=DIP 2=DPUP 3=DIPUP */
/* DrawPrimitiveUP samples (first 8 calls per stats interval): primitive
 * count, vertex stride and the first vertex position of the inline data. */
struct DpupSample {
    UINT prims;
    UINT stride;
    float v0[3];
};
DpupSample g_dpup_samples[8] = {};
int g_dpup_sample_count = 0;
using SetVsConstFn = HRESULT (WINAPI *)(IDirect3DDevice9 *, UINT, const float *, UINT);

Create9Fn g_original_create9 = nullptr;
CreateDeviceFn g_original_create_device = nullptr;
SwapPresentFn g_original_swapchain_present = nullptr;
DrawIndexedFn g_original_draw_indexed = nullptr;
SetVsConstFn g_original_set_vs_const = nullptr;
UINT g_vs_const_max = 0;
UINT g_vs_const_total = 0;
float g_vs_const[96][4] = {};
bool g_drawconst = false;
bool g_census_on = false;
DWORD g_census_frames = 0;
IDirect3DDevice9 *g_captured_device = nullptr;
DWORD *g_iat_entry = nullptr;
DWORD g_iat_original = 0;
void *g_d3d9_vtable[24] = {};
bool g_installed = false;
bool g_device_logged = false;

/* Optional DrawIndexedPrimitive probe (research/diagnostics): when the
 * environment variable ZOMBIES_MANAGER_DRAWLOG names a marker file and that
 * file exists, draw calls are written to the overlay log (capped) until the
 * marker is removed. Used to identify model draw signatures for chams. */
char g_drawlog_path[512] = {};
bool g_drawlog_marker_seen = false;
DWORD g_drawlog_last_check = 0;
int g_drawlog_frames_left = 0;
int g_drawlog_capture = 0;
int g_drawlog_lines = 0;
unsigned long g_drawlog_frame = 0;
constexpr int kDrawlogMaxLines = 60000;

HRESULT WINAPI hook_reset(IDirect3DDevice9 *device, D3DPRESENT_PARAMETERS *params);
HRESULT WINAPI hook_present(IDirect3DDevice9 *device, const RECT *src, const RECT *dst,
                            HWND override_window, const RGNDATA *dirty);
HRESULT WINAPI hook_swapchain_present(IDirect3DSwapChain9 *swapchain, const RECT *src,
                                      const RECT *dst, HWND override_window,
                                      const RGNDATA *dirty, DWORD flags);
HRESULT WINAPI hook_draw_indexed_primitive(IDirect3DDevice9 *device, D3DPRIMITIVETYPE type,
                                           INT base_vertex_index, UINT min_vertex_index,
                                           UINT num_vertices, UINT start_index, UINT prim_count);
HRESULT WINAPI hook_draw_primitive(IDirect3DDevice9 *device, D3DPRIMITIVETYPE type,
                                   UINT start_vertex, UINT prim_count);
HRESULT WINAPI hook_draw_primitive_up(IDirect3DDevice9 *device, D3DPRIMITIVETYPE type,
                                      UINT prim_count, const void *data, UINT stride);
HRESULT WINAPI hook_draw_indexed_up(IDirect3DDevice9 *device, D3DPRIMITIVETYPE type,
                                    UINT min_vertex_idx, UINT vertex_count, UINT prim_count,
                                    const void *index_data, D3DFORMAT index_format,
                                    const void *data, UINT stride);
HRESULT WINAPI hook_set_vs_const_f(IDirect3DDevice9 *device, UINT reg_idx, const float *data,
                                   UINT count);
void parse_probe_env();
void refresh_probe_file();
bool census_draw(IDirect3DDevice9 *device, IDirect3DVertexBuffer9 *vb, UINT offset,
                 UINT stride, UINT num_vertices, UINT prim_count, const void *tex);
void census_end_frame();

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
    enum { kResetIndex = 16, kPresentIndex = 17, kDrawPrimitiveIndex = 81,
           kDrawIndexedIndex = 82, kDrawPrimitiveUpIndex = 83,
           kDrawIndexedUpIndex = 84, kSetVsConstIndex = 94 };
    g_original_reset = reinterpret_cast<ResetFn>(vtbl[kResetIndex]);
    g_original_present = reinterpret_cast<PresentFn>(vtbl[kPresentIndex]);
    g_original_draw_primitive = reinterpret_cast<DrawPrimitiveFn>(vtbl[kDrawPrimitiveIndex]);
    g_original_draw_indexed = reinterpret_cast<DrawIndexedFn>(vtbl[kDrawIndexedIndex]);
    g_original_draw_primitive_up = reinterpret_cast<DrawPrimitiveUpFn>(vtbl[kDrawPrimitiveUpIndex]);
    g_original_draw_indexed_up = reinterpret_cast<DrawIndexedUpFn>(vtbl[kDrawIndexedUpIndex]);
    g_original_set_vs_const = reinterpret_cast<SetVsConstFn>(vtbl[kSetVsConstIndex]);
    if (g_original_reset == nullptr || g_original_present == nullptr) {
        ZM_LOG_ERROR("Device vtable Reset/Present entries are null");
        return false;
    }

    uintptr_t page = reinterpret_cast<uintptr_t>(&vtbl[kResetIndex]) & ~(uintptr_t)0xFFF;
    SIZE_T span = ((reinterpret_cast<uintptr_t>(&vtbl[kSetVsConstIndex]) + sizeof(void *)) - page + 0xFFF) & ~(SIZE_T)0xFFF;
    DWORD old_protect = 0;
    if (!VirtualProtect(reinterpret_cast<void *>(page), span, PAGE_EXECUTE_READWRITE, &old_protect)) {
        ZM_LOG_ERROR("VirtualProtect(device vtable) failed: %lu", (unsigned long)GetLastError());
        return false;
    }
    vtbl[kResetIndex] = reinterpret_cast<void *>(&hook_reset);
    vtbl[kPresentIndex] = reinterpret_cast<void *>(&hook_present);
    if (g_original_draw_primitive != nullptr) {
        vtbl[kDrawPrimitiveIndex] = reinterpret_cast<void *>(&hook_draw_primitive);
    }
    if (g_original_draw_indexed != nullptr) {
        vtbl[kDrawIndexedIndex] = reinterpret_cast<void *>(&hook_draw_indexed_primitive);
    }
    if (g_original_draw_primitive_up != nullptr) {
        vtbl[kDrawPrimitiveUpIndex] = reinterpret_cast<void *>(&hook_draw_primitive_up);
    }
    if (g_original_draw_indexed_up != nullptr) {
        vtbl[kDrawIndexedUpIndex] = reinterpret_cast<void *>(&hook_draw_indexed_up);
    }
    if (g_original_set_vs_const != nullptr) {
        vtbl[kSetVsConstIndex] = reinterpret_cast<void *>(&hook_set_vs_const_f);
    }
    DWORD ignored = 0;
    VirtualProtect(reinterpret_cast<void *>(page), span, old_protect, &ignored);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<LPCVOID>(page), span);
    ZM_LOG_INFO("D3D9 device hooked: vtable=%p Present=%p Reset=%p DrawIndexedPrimitive=%p "
                "(original Present=%p Reset=%p DrawIndexed=%p)",
                (void *)vtbl, (void *)&hook_present, (void *)&hook_reset,
                (void *)&hook_draw_indexed_primitive, (void *)g_original_present,
                (void *)g_original_reset, (void *)g_original_draw_indexed);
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
    DWORD drawlog_len = GetEnvironmentVariableA("ZOMBIES_MANAGER_DRAWLOG", g_drawlog_path,
                                                (DWORD)sizeof(g_drawlog_path));
    if (drawlog_len == 0 || drawlog_len >= sizeof(g_drawlog_path)) {
        g_drawlog_path[0] = '\0';
    } else {
        ZM_LOG_INFO("Draw log marker path: %s", g_drawlog_path);
    }
    char dc[8] = {};
    DWORD dc_len = GetEnvironmentVariableA("ZOMBIES_MANAGER_DRAWCONST", dc, (DWORD)sizeof(dc));
    g_drawconst = dc_len > 0 && dc[0] != '0';
    {
        char ds[8] = {};
        const DWORD ds_len = GetEnvironmentVariableA("ZOMBIES_MANAGER_DRAWSTATS", ds,
                                                     (DWORD)sizeof(ds));
        g_drawstats = ds_len > 0 && ds[0] != '0';
    }
    {
        char cs[8] = {};
        const DWORD cs_len = GetEnvironmentVariableA("ZOMBIES_MANAGER_CENSUS", cs,
                                                     (DWORD)sizeof(cs));
        g_census_on = cs_len > 0 && cs[0] != '0';
    }
    parse_probe_env();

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

/* Called once per Present: advances the frame counter and, when the marker
 * file appears, starts a 2-frame DrawIndexedPrimitive capture. */
void drawlog_frame()
{
    refresh_probe_file();
    census_end_frame();
    chams::end_frame(); /* finish the chams texture-learning frame */
    g_drawstats_frame++;
    if (g_drawstats && g_drawstats_frame % 120 == 0) {
        ZM_LOG_INFO("DRAWSTATS per-frame avg over %lu frames: DP=%.1f DIP=%.1f DPUP=%.1f DIPUP=%.1f",
                    g_drawstats_frame, g_drawstats_count[0] / 120.0, g_drawstats_count[1] / 120.0,
                    g_drawstats_count[2] / 120.0, g_drawstats_count[3] / 120.0);
        char dl[700];
        size_t doff = 0;
        for (int k = 0; k < g_dpup_sample_count && k < 8 && doff + 64 < sizeof(dl); ++k) {
            const DpupSample &s = g_dpup_samples[k];
            doff += (size_t)snprintf(dl + doff, sizeof(dl) - doff, " | prims=%u stride=%u V0=%.1f,%.1f,%.1f",
                                     s.prims, s.stride, s.v0[0], s.v0[1], s.v0[2]);
        }
        dl[doff] = '\0';
        ZM_LOG_INFO("DPUP samples over %lu frames:%s", 120UL, doff > 0 ? dl : " (none)");
        g_dpup_sample_count = 0;
        g_drawstats_count[0] = g_drawstats_count[1] = g_drawstats_count[2] =
            g_drawstats_count[3] = 0;
    }
    g_drawlog_frame++;
    if (g_drawlog_frames_left > 0) {
        g_drawlog_frames_left--;
    }
    if (g_drawlog_path[0] == '\0') {
        return;
    }
    const DWORD now = GetTickCount();
    if (now - g_drawlog_last_check < 100) {
        return;
    }
    g_drawlog_last_check = now;
    const bool exists = GetFileAttributesA(g_drawlog_path) != INVALID_FILE_ATTRIBUTES;
    if (exists && !g_drawlog_marker_seen) {
        g_drawlog_marker_seen = true;
        g_drawlog_frames_left = 2;
        g_drawlog_capture++;
        ZM_LOG_INFO("DRAW capture %d start at frame %lu (lines so far %d)",
                    g_drawlog_capture, g_drawlog_frame, g_drawlog_lines);
        overlay::log_world_for_drawlog();
    } else if (!exists) {
        g_drawlog_marker_seen = false;
    }
}

HRESULT WINAPI hook_present(IDirect3DDevice9 *device, const RECT *src, const RECT *dst,
                            HWND override_window, const RGNDATA *dirty)
{
    static bool logged_first = false;
    if (!logged_first) {
        logged_first = true;
        ZM_LOG_INFO("Present hook fired for the first time (device=%p, hwnd=%p)",
                    (void *)device, (void *)override_window);
    }
    drawlog_frame();
    overlay::on_present(device, src, dst, override_window, dirty);
    if (g_original_present != nullptr) {
        return g_original_present(device, src, dst, override_window, dirty);
    }
    return D3D_OK;
}

/* Flat-colour textures used by the chams override (slots 0/1: visible and
 * hidden chams colour; slots 2..5: research probe colours). */
constexpr int kSolidSlots = 6;
IDirect3DTexture9 *g_solid_tex[kSolidSlots] = {};
D3DCOLOR g_solid_color[kSolidSlots] = {};

/* Research probe (ZOMBIES_MANAGER_CHAMS_PROBE=ptr,ptr,... or a file named by
 * ZOMBIES_MANAGER_CHAMS_PROBE_FILE containing the same list, re-read while
 * the game runs): paints up to four specific textures in solid colours so a
 * screenshot shows which object uses each candidate texture. Purely a
 * diagnostic for tuning chams detection. */
uintptr_t g_probe_tex[4] = {};
int g_probe_count = 0;
bool g_probe_parsed = false;
DWORD g_probe_file_check = 0;
char g_probe_file[512] = {};
const D3DCOLOR kProbeColors[4] = { 0xFFFF0000u, 0xFF00FF00u, 0xFF0050FFu, 0xFFFFFF00u };
/* Signature probe: when the probe text contains "sig1842", the texture of any
 * draw with 1842 vertices / 1764 primitives (the first-person gun model) is
 * painted red for the rest of the session. Lets a screenshot confirm which
 * object the signature belongs to without knowing per-launch pointers. */
bool g_sig_probe = false;
uintptr_t g_sig_tex = 0;

/* Texture census (env ZOMBIES_MANAGER_CENSUS=1): per-frame per-texture draw
 * statistics with an example mesh signature, logged every 180 frames. Used
 * to pick candidate textures for the probe without a full draw capture. */
struct CensusEntry {
    const void *tex;
    int total;
    int s32;
    int s32_model;
    unsigned sample_v;
    unsigned sample_p;
    float sample_v0[3];
    uintptr_t vs;
    uintptr_t ps;
};
constexpr int kCensusSlots = 256;
CensusEntry g_census[kCensusSlots];
/* Persistent per-texture classification (model-space vertices or not). The
 * vertex buffer is inspected only once per texture per session, so the census
 * adds no measurable per-frame cost. */
struct CensusClass {
    const void *tex;
    int model;
    unsigned nv;
    unsigned prims;
    float v0[3];
};
CensusClass g_census_class[kCensusSlots];

uintptr_t hex_ptr(const char *s)
{
    while (*s == ' ' || *s == '\t' || *s == ',') {
        ++s;
    }
    return (uintptr_t)std::strtoul(s, nullptr, 16);
}

void parse_probe_text(const char *buf)
{
    uintptr_t list[4] = {};
    int n = 0;
    bool sig = false;
    const char *p = buf;
    while (*p != '\0') {
        while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t' || *p == ',') {
            ++p;
        }
        if (*p == '\0') {
            break;
        }
        const char *start = p;
        while (*p != '\0' && *p != ',' && *p != ' ' && *p != '\n' && *p != '\r' &&
               *p != '\t') {
            ++p;
        }
        const size_t len = (size_t)(p - start);
        if (len == 7 && std::strncmp(start, "sig1842", 7) == 0) {
            sig = true;
            continue;
        }
        const uintptr_t v = hex_ptr(start);
        if (v != 0 && n < 4) {
            list[n++] = v;
        }
    }
    if (sig != g_sig_probe) {
        g_sig_probe = sig;
        g_sig_tex = 0;
    } else if (!sig) {
        g_sig_tex = 0;
    }
    bool changed = (n != g_probe_count);
    for (int i = 0; !changed && i < n; ++i) {
        changed = list[i] != g_probe_tex[i];
    }
    if (!changed) {
        return;
    }
    g_probe_count = n;
    for (int i = 0; i < 4; ++i) {
        g_probe_tex[i] = i < n ? list[i] : 0;
    }
    if (n > 0) {
        ZM_LOG_INFO("Chams probe: %d texture(s): %p %p %p %p", n, (void *)g_probe_tex[0],
                    (void *)g_probe_tex[1], (void *)g_probe_tex[2], (void *)g_probe_tex[3]);
    }
}

bool census_draw(IDirect3DDevice9 *device, IDirect3DVertexBuffer9 *vb, UINT offset,
                 UINT stride, UINT num_vertices, UINT prim_count, const void *tex)
{
    (void)device;
    if (!g_census_on || tex == nullptr) {
        return false;
    }
    uintptr_t h = reinterpret_cast<uintptr_t>(tex);
    h = (h >> 4) ^ (h >> 12);
    int slot = (int)(h & (kCensusSlots - 1));
    CensusEntry *e = nullptr;
    for (int i = 0; i < kCensusSlots; ++i) {
        CensusEntry &c = g_census[(slot + i) & (kCensusSlots - 1)];
        if (c.tex == nullptr) {
            c.tex = tex;
            c.total = 0;
            c.s32 = 0;
            c.s32_model = 0;
            c.sample_v = 0;
            c.sample_p = 0;
            e = &c;
            break;
        }
        if (c.tex == tex) {
            e = &c;
            break;
        }
    }
    if (e == nullptr) {
        return false;
    }
    e->total++;
    if (stride == 32) {
        e->s32++;
        /* Look up (or compute once) whether this texture's vertices live in
         * model space. The vertex buffer is only locked on first sight, so
         * the per-draw cost is just a small table lookup. */
        uintptr_t ch = reinterpret_cast<uintptr_t>(tex);
        ch = (ch >> 4) ^ (ch >> 12);
        int cslot = (int)(ch & (kCensusSlots - 1));
        CensusClass *cc = nullptr;
        for (int i = 0; i < kCensusSlots; ++i) {
            CensusClass &c = g_census_class[(cslot + i) & (kCensusSlots - 1)];
            if (c.tex == nullptr) {
                c.tex = tex;
                c.model = -1;
                cc = &c;
                break;
            }
            if (c.tex == tex) {
                cc = &c;
                break;
            }
        }
        if (cc != nullptr) {
            if (cc->model < 0) {
                cc->model = 0;
                if (vb != nullptr) {
                    D3DVERTEXBUFFER_DESC vdesc;
                    void *vdata = nullptr;
                    if (SUCCEEDED(vb->GetDesc(&vdesc)) && offset + 16 <= vdesc.Size &&
                        SUCCEEDED(vb->Lock(0, 0, &vdata, D3DLOCK_READONLY)) &&
                        vdata != nullptr) {
                        const float *vp = reinterpret_cast<const float *>(
                            reinterpret_cast<const char *>(vdata) + offset);
                        cc->v0[0] = vp[0];
                        cc->v0[1] = vp[1];
                        cc->v0[2] = vp[2];
                        cc->nv = num_vertices;
                        cc->prims = prim_count;
                        if (vp[0] > -400.0f && vp[0] < 400.0f && vp[1] > -400.0f &&
                            vp[1] < 400.0f && vp[2] > -400.0f && vp[2] < 400.0f) {
                            cc->model = 1;
                        }
                        vb->Unlock();
                    }
                }
            }
            if (cc->model > 0) {
                e->s32_model++;
                if (e->sample_v == 0) {
                    e->sample_v = cc->nv;
                    e->sample_p = cc->prims;
                    e->sample_v0[0] = cc->v0[0];
                    e->sample_v0[1] = cc->v0[1];
                    e->sample_v0[2] = cc->v0[2];
                }
            }
        }
    }
    return true;
}

void census_end_frame()
{
    if (!g_census_on) {
        return;
    }
    g_census_frames++;
    if (g_census_frames % 60 != 0) {
        return;
    }
    int alive = 0;
    int on_screen = 0;
    overlay::debug_counts(&alive, &on_screen);
    /* Sort indices by s32_model desc, then total desc (simple selection). */
    int order[kCensusSlots];
    int n = 0;
    for (int i = 0; i < kCensusSlots; ++i) {
        if (g_census[i].tex != nullptr) {
            order[n++] = i;
        }
    }
    for (int i = 0; i < n; ++i) {
        for (int j = i + 1; j < n; ++j) {
            const CensusEntry &a = g_census[order[i]];
            const CensusEntry &b = g_census[order[j]];
            if (b.s32_model > a.s32_model ||
                (b.s32_model == a.s32_model && b.total > a.total)) {
                const int t = order[i];
                order[i] = order[j];
                order[j] = t;
            }
        }
    }
    for (int part = 0; part < 2; ++part) {
        char line[1900];
        size_t off = 0;
        const int k0 = part * 22;
        const int k1 = k0 + 22;
        for (int k = k0; k < n && k < k1 && off + 60 < sizeof(line); ++k) {
            const CensusEntry &e = g_census[order[k]];
            off += (size_t)snprintf(line + off, sizeof(line) - off,
                                    " | %p m=%.2f t=%.1f %u/%u", e.tex,
                                    e.s32_model / 60.0, e.total / 60.0, e.sample_v,
                                    e.sample_p);
        }
        line[off] = '\0';
        ZM_LOG_INFO("CENSUS%c frame=%lu z=%d os=%d%s", part == 0 ? 'A' : 'B',
                    g_census_frames, alive, on_screen, off > 0 ? line : " | (none)");
    }
    std::memset(g_census, 0, sizeof(g_census));
}

void parse_probe_env()
{
    if (g_probe_parsed) {
        return;
    }
    g_probe_parsed = true;
    char file[512] = {};
    const DWORD fn = GetEnvironmentVariableA("ZOMBIES_MANAGER_CHAMS_PROBE_FILE", file,
                                             (DWORD)sizeof(file));
    if (fn > 0 && fn < sizeof(file)) {
        ZM_LOG_INFO("Chams probe file: %s", file);
        std::strncpy(g_probe_file, file, sizeof(g_probe_file) - 1);
        g_probe_file[sizeof(g_probe_file) - 1] = '\0';
        FILE *f = std::fopen(file, "r");
        if (f != nullptr) {
            char buf[256] = {};
            const size_t rn = std::fread(buf, 1, sizeof(buf) - 1, f);
            std::fclose(f);
            buf[rn] = '\0';
            parse_probe_text(buf);
        }
    }
    char buf[256] = {};
    const DWORD n = GetEnvironmentVariableA("ZOMBIES_MANAGER_CHAMS_PROBE", buf,
                                            (DWORD)sizeof(buf));
    if (n > 0 && n < sizeof(buf)) {
        parse_probe_text(buf);
    }
}

void refresh_probe_file()
{
    if (g_probe_file[0] == '\0') {
        return; /* feature not configured: zero work per frame */
    }
    if (g_probe_file_check == 0) {
        g_probe_file_check = GetTickCount();
        return;
    }
    const DWORD now = GetTickCount();
    if (now - g_probe_file_check < 250) {
        return;
    }
    g_probe_file_check = now;
    FILE *f = std::fopen(g_probe_file, "r");
    if (f == nullptr) {
        return;
    }
    char buf[256] = {};
    const size_t rn = std::fread(buf, 1, sizeof(buf) - 1, f);
    std::fclose(f);
    buf[rn] = '\0';
    parse_probe_text(buf);
}

IDirect3DTexture9 *solid_texture(IDirect3DDevice9 *device, int slot, D3DCOLOR color)
{
    if (g_solid_tex[slot] != nullptr && g_solid_color[slot] == color) {
        return g_solid_tex[slot];
    }
    if (g_solid_tex[slot] != nullptr) {
        g_solid_tex[slot]->Release();
        g_solid_tex[slot] = nullptr;
        g_solid_color[slot] = 0;
    }
    IDirect3DTexture9 *tex = nullptr;
    if (FAILED(device->CreateTexture(8, 8, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &tex, nullptr)) ||
        tex == nullptr) {
        return nullptr;
    }
    D3DLOCKED_RECT lr;
    if (SUCCEEDED(tex->LockRect(0, &lr, nullptr, 0))) {
        for (int y = 0; y < 8; ++y) {
            DWORD *row = reinterpret_cast<DWORD *>(static_cast<unsigned char *>(lr.pBits) + y * lr.Pitch);
            for (int x = 0; x < 8; ++x) {
                row[x] = color;
            }
        }
        tex->UnlockRect(0);
        g_solid_tex[slot] = tex;
        g_solid_color[slot] = color;
        return tex;
    }
    tex->Release();
    return nullptr;
}

HRESULT WINAPI hook_reset(IDirect3DDevice9 *device, D3DPRESENT_PARAMETERS *params)
{
    for (int i = 0; i < kSolidSlots; ++i) {
        if (g_solid_tex[i] != nullptr) {
            g_solid_tex[i]->Release();
            g_solid_tex[i] = nullptr;
            g_solid_color[i] = 0;
        }
    }
    chams::reset();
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
    drawlog_frame();
    overlay::on_present(g_captured_device, src, dst, override_window, dirty);
    if (g_original_swapchain_present != nullptr) {
        return g_original_swapchain_present(swapchain, src, dst, override_window, dirty, flags);
    }
    return D3D_OK;
}

HRESULT WINAPI hook_draw_primitive(IDirect3DDevice9 *device, D3DPRIMITIVETYPE type,
                                   UINT start_vertex, UINT prim_count)
{
    g_drawstats_count[0]++;
    if (g_original_draw_primitive == nullptr) {
        return D3DERR_INVALIDCALL;
    }
    return g_original_draw_primitive(device, type, start_vertex, prim_count);
}

HRESULT WINAPI hook_draw_primitive_up(IDirect3DDevice9 *device, D3DPRIMITIVETYPE type,
                                      UINT prim_count, const void *data, UINT stride)
{
    g_drawstats_count[2]++;
    if (g_drawstats && g_dpup_sample_count < 8) {
        DpupSample &s = g_dpup_samples[g_dpup_sample_count++];
        s.prims = prim_count;
        s.stride = stride;
        s.v0[0] = s.v0[1] = s.v0[2] = 0.0f;
        if (data != nullptr) {
            const float *fp = reinterpret_cast<const float *>(data);
            s.v0[0] = fp[0];
            s.v0[1] = fp[1];
            s.v0[2] = fp[2];
        }
    }
    if (g_original_draw_primitive_up == nullptr) {
        return D3DERR_INVALIDCALL;
    }
    return g_original_draw_primitive_up(device, type, prim_count, data, stride);
}

HRESULT WINAPI hook_draw_indexed_up(IDirect3DDevice9 *device, D3DPRIMITIVETYPE type,
                                    UINT min_vertex_idx, UINT vertex_count, UINT prim_count,
                                    const void *index_data, D3DFORMAT index_format,
                                    const void *data, UINT stride)
{
    g_drawstats_count[3]++;
    if (g_original_draw_indexed_up == nullptr) {
        return D3DERR_INVALIDCALL;
    }
    return g_original_draw_indexed_up(device, type, min_vertex_idx, vertex_count, prim_count,
                                      index_data, index_format, data, stride);
}

HRESULT WINAPI hook_draw_indexed_primitive(IDirect3DDevice9 *device, D3DPRIMITIVETYPE type,
                                           INT base_vertex_index, UINT min_vertex_index,
                                           UINT num_vertices, UINT start_index, UINT prim_count)
{
    g_drawstats_count[1]++;
    const bool chams_on = chams::enabled();
    const bool logging = g_drawlog_path[0] != '\0' && g_drawlog_frames_left > 0 &&
                         g_drawlog_lines < kDrawlogMaxLines;
    const bool probe_on = g_probe_count > 0 || g_sig_probe || g_census_on;

    IDirect3DVertexBuffer9 *vb = nullptr;
    UINT stride = 0;
    UINT offset = 0;
    IDirect3DBaseTexture9 *tex0 = nullptr;
    if (chams_on || logging || probe_on) {
        device->GetStreamSource(0, &vb, &offset, &stride);
        device->GetTexture(0, &tex0);
    }
    if (g_census_on && tex0 != nullptr) {
        census_draw(device, vb, offset, stride, num_vertices, prim_count, tex0);
    }

    /* Research probe: paint specific candidate textures in solid colours. */
    if (probe_on && tex0 != nullptr) {
        if (g_sig_probe && num_vertices == 1842 && prim_count == 1764 &&
            g_sig_tex != (uintptr_t)tex0) {
            g_sig_tex = (uintptr_t)tex0;
            ZM_LOG_INFO("Chams probe: sig1842 texture %p", (void *)tex0);
        }
        int paint_slot = -1;
        if (g_sig_tex != 0 && (uintptr_t)tex0 == g_sig_tex) {
            paint_slot = 0;
        }
        for (int i = 0; i < g_probe_count; ++i) {
            if ((uintptr_t)tex0 == g_probe_tex[i]) {
                paint_slot = i;
                break;
            }
        }
        if (paint_slot >= 0 && g_original_draw_indexed != nullptr) {
            IDirect3DTexture9 *ptex = solid_texture(device, 2 + (paint_slot % 4),
                                                    kProbeColors[paint_slot % 4]);
            if (ptex != nullptr) {
                device->SetTexture(0, ptex);
                const HRESULT phr = g_original_draw_indexed(
                    device, type, base_vertex_index, min_vertex_index, num_vertices,
                    start_index, prim_count);
                device->SetTexture(0, tex0);
                if (vb != nullptr) vb->Release();
                if (tex0 != nullptr) tex0->Release();
                return phr;
            }
        }
    }

    /* Chams: recolour learned character-model textures. A hidden-colour pass
     * with depth testing off draws first (visible through walls); the visible
     * colour pass then uses the original depth state so parts in front of
     * world geometry get the visible colour and occluded parts keep the
     * hidden colour. */
    if (chams_on) {
        chams::observe_draw(tex0, stride, num_vertices, prim_count);
        if (tex0 != nullptr && chams::is_target(tex0) && g_original_draw_indexed != nullptr) {
            IDirect3DTexture9 *vtex = solid_texture(device, 0, chams::visible_color());
            IDirect3DTexture9 *htex = solid_texture(device, 1, chams::hidden_color());
            if (vtex != nullptr) {
                DWORD orig_zen = TRUE;
                device->GetRenderState(D3DRS_ZENABLE, &orig_zen);
                HRESULT hr = D3D_OK;
                if (chams::through_walls() && htex != nullptr) {
                    device->SetTexture(0, htex);
                    device->SetRenderState(D3DRS_ZENABLE, FALSE);
                    (void)g_original_draw_indexed(device, type, base_vertex_index,
                                                  min_vertex_index, num_vertices, start_index,
                                                  prim_count);
                }
                device->SetRenderState(D3DRS_ZENABLE, orig_zen);
                device->SetTexture(0, vtex);
                hr = g_original_draw_indexed(device, type, base_vertex_index, min_vertex_index,
                                             num_vertices, start_index, prim_count);
                device->SetTexture(0, tex0);
                if (vb != nullptr) vb->Release();
                if (tex0 != nullptr) tex0->Release();
                return hr;
            }
        }
    }

    if (logging) {
        IDirect3DVertexShader9 *vs = nullptr;
        IDirect3DPixelShader9 *ps = nullptr;
        device->GetVertexShader(&vs);
        device->GetPixelShader(&ps);
        g_drawlog_lines++;
        char vinfo[160];
        vinfo[0] = '\0';
        if (vb != nullptr && (stride == 32 || stride == 44) && min_vertex_index < 500000) {
            D3DVERTEXBUFFER_DESC vdesc;
            const size_t idx = (size_t)(base_vertex_index > 0 ? base_vertex_index : 0) + min_vertex_index;
            const size_t byte_off = (size_t)offset + idx * stride;
            void *vdata = nullptr;
            if (SUCCEEDED(vb->GetDesc(&vdesc)) &&
                byte_off + (size_t)2 * stride <= (size_t)vdesc.Size) {
                if (SUCCEEDED(vb->Lock(0, 0, &vdata, D3DLOCK_READONLY)) && vdata != nullptr) {
                    const float *vp = reinterpret_cast<const float *>(
                        reinterpret_cast<const char *>(vdata) + byte_off);
                    snprintf(vinfo, sizeof(vinfo), " V0=%.1f,%.1f,%.1f V1=%.1f,%.1f,%.1f",
                             vp[0], vp[1], vp[2], vp[stride / 4], vp[stride / 4 + 1],
                             vp[stride / 4 + 2]);
                    vb->Unlock();
                } else {
                    snprintf(vinfo, sizeof(vinfo), " V0=lockfail");
                }
            } else {
                snprintf(vinfo, sizeof(vinfo), " V0=oob off=%lu size=%lu idx=%lu",
                         (unsigned long)byte_off, (unsigned long)vdesc.Size, (unsigned long)idx);
            }
        }
        ZM_LOG_INFO("DRAW cap=%d f=%lu #%d type=%d baseV=%d minV=%u numV=%u start=%u prims=%u "
                    "stride=%lu off=%lu vs=%p ps=%p tex=%p cmax=%u ctotal=%u%s",
                    g_drawlog_capture, g_drawlog_frame, g_drawlog_lines, (int)type,
                    (int)base_vertex_index, min_vertex_index, num_vertices, start_index,
                    prim_count, (unsigned long)stride, (unsigned long)offset, (void *)vs,
                    (void *)ps, (void *)tex0, g_vs_const_max, g_vs_const_total, vinfo);
        if (g_drawconst) {
            /* Dump all 96 vertex-shader constant registers in two lines (A:
             * c0-c39, B: c40-c95) so bone matrices / world transforms beyond
             * the first 40 registers are visible in the draw log. */
            for (int part = 0; part < 2; ++part) {
                char buf[1600];
                size_t off = 0;
                const int r0 = part == 0 ? 0 : 40;
                const int r1 = part == 0 ? 40 : 96;
                for (int r = r0; r < r1 && r < 96 && off + 48 < sizeof(buf); ++r) {
                    off += (size_t)snprintf(buf + off, sizeof(buf) - off, "%.1f,%.1f,%.1f,%.1f;",
                                            g_vs_const[r][0], g_vs_const[r][1],
                                            g_vs_const[r][2], g_vs_const[r][3]);
                }
                buf[off] = '\0';
                ZM_LOG_INFO("VCAP #%d %c: %s", g_drawlog_lines, part == 0 ? 'A' : 'B', buf);
            }
        }
        g_vs_const_max = 0;
        g_vs_const_total = 0;
        if (vs != nullptr) vs->Release();
        if (ps != nullptr) ps->Release();
    }

    if (vb != nullptr) vb->Release();
    if (tex0 != nullptr) tex0->Release();
    if (g_original_draw_indexed == nullptr) {
        return D3DERR_INVALIDCALL;
    }
    return g_original_draw_indexed(device, type, base_vertex_index, min_vertex_index,
                                   num_vertices, start_index, prim_count);
}

HRESULT WINAPI hook_set_vs_const_f(IDirect3DDevice9 *device, UINT reg_idx, const float *data,
                                   UINT count)
{
    if (reg_idx + count > g_vs_const_max) {
        g_vs_const_max = reg_idx + count;
    }
    g_vs_const_total += count;
    for (UINT i = 0; i < count && reg_idx + i < 96; ++i) {
        for (int k = 0; k < 4; ++k) {
            g_vs_const[reg_idx + i][k] = data[i * 4 + k];
        }
    }
    if (g_original_set_vs_const == nullptr) {
        return D3DERR_INVALIDCALL;
    }
    return g_original_set_vs_const(device, reg_idx, data, count);
}

} /* namespace */

bool installed()
{
    return g_installed;
}

} /* namespace hooks */
