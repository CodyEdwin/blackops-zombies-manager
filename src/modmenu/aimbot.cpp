/*
 * aimbot.cpp - Target selection, smooth aim math and camera override hook.
 */
#include "aimbot.hpp"

#include <xinput.h>

#include "log.hpp"
#include "memory.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

/* Global shared with the injected trampoline (see aimbot.hpp). */
AimOverride g_zm_aim = { 0, 0.0f, 0.0f, 0 };

namespace {

/*
 * Camera setup block in the Collection Edition BlackOps.exe (VA 0x0079413c):
 *
 *   C6 80 A0 44 0A 00 00   mov byte ptr [eax+0xA44A0], 0
 *   E8 xx xx xx xx         call 0x5C0840
 *   D9 9E B4 9C 0A 00      fstps [esi+0xA9CB4]
 *   83 C4 04               add esp, 4
 *   F6 45 0C 08            test byte ptr [ebp+0xC], 8
 *
 * At this point ebp = &cgame->view (where pitch/yaw live at +0x180/+0x184)
 * and eax = cgame base. We patch the 7-byte first instruction with a 5-byte
 * relative jump plus two NOPs. The trampoline reproduces the original store
 * and, when g_zm_aim.active is set, writes the override angles into
 * [ebp+0x180] / [ebp+0x184] before jumping back to the call instruction.
 */
const char *const kCameraSetupPattern =
    "C6 80 A0 44 0A 00 00 E8 ? ? ? ? D9 9E B4 9C 0A 00 83 C4 04 F6 45 0C 08";

constexpr size_t kPatchLength = 7;   /* bytes replaced at the patch site */
constexpr size_t kTrampolineSize = 64;
constexpr uint32_t kViewPitchOffset = 0x180;
constexpr uint32_t kViewYawOffset = 0x184;
constexpr uint32_t kViewAngleStateOffset = 0xA44A0;

/* Allocate RWX memory within +/-1 GB of the patch site so a rel32 jump fits. */
void *alloc_near(uintptr_t near_addr, size_t size)
{
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uintptr_t step = si.dwAllocationGranularity != 0 ? si.dwAllocationGranularity : 0x10000;
    const uintptr_t lo = near_addr > 0x20000000u ? near_addr - 0x10000000u : 0x00100000u;
    const uintptr_t hi = near_addr + 0x10000000u;
    for (uintptr_t hint = (lo + step - 1) & ~(step - 1); hint < hi; hint += step * 4) {
        MEMORY_BASIC_INFORMATION mbi;
        if (VirtualQuery((LPCVOID)hint, &mbi, sizeof(mbi)) == 0) {
            continue;
        }
        if (mbi.State != MEM_FREE || mbi.RegionSize < size) {
            continue;
        }
        void *mem = VirtualAlloc((LPVOID)hint, size, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        if (mem != nullptr) {
            return mem;
        }
    }
    return VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
}

float wrap_deg(float angle)
{
    while (angle > 180.0f) {
        angle -= 360.0f;
    }
    while (angle <= -180.0f) {
        angle += 360.0f;
    }
    return angle;
}

double now_seconds()
{
    static LARGE_INTEGER freq = {};
    if (freq.QuadPart == 0) {
        QueryPerformanceFrequency(&freq);
    }
    LARGE_INTEGER counter;
    QueryPerformanceCounter(&counter);
    return (double)counter.QuadPart / (double)freq.QuadPart;
}

} /* namespace */

bool Aimbot::ads_held(bool rmb_down)
{
    /* Ignore input when another application owns the foreground window. */
    HWND fg = GetForegroundWindow();
    if (fg != nullptr) {
        DWORD pid = 0;
        GetWindowThreadProcessId(fg, &pid);
        if (pid != GetCurrentProcessId()) {
            return false;
        }
    }
    /* Keyboard/mouse: right mouse button tracked via window messages
     * (WM_RBUTTONDOWN / WM_RBUTTONUP) instead of GetAsyncKeyState). */
    if (rmb_down) {
        return true;
    }
    /* Controller: left trigger (BO1 default ADS binding). */
    XINPUT_STATE state;
    for (DWORD slot = 0; slot < XUSER_MAX_COUNT; ++slot) {
        std::memset(&state, 0, sizeof(state));
        if (XInputGetState(slot, &state) == ERROR_SUCCESS) {
            if (state.Gamepad.bLeftTrigger > 64) {
                return true;
            }
            break;
        }
    }
    return false;
}

bool Aimbot::install_hook()
{
    const uintptr_t site = mem::pattern_scan(kCameraSetupPattern);
    if (site == 0) {
        ZM_LOG_WARN("Aimbot: camera setup pattern not found on this game build; aimbot unavailable");
        return false;
    }
    patch_site_ = site;

    uint8_t *tramp = reinterpret_cast<uint8_t *>(alloc_near(site, kTrampolineSize));
    if (tramp == nullptr) {
        ZM_LOG_WARN("Aimbot: could not allocate trampoline memory");
        return false;
    }
    std::memset(tramp, 0xCC, kTrampolineSize);

    const uint32_t active_addr = (uint32_t)(uintptr_t)&g_zm_aim.active;
    const uint32_t pitch_addr = (uint32_t)(uintptr_t)&g_zm_aim.pitch;
    const uint32_t yaw_addr = (uint32_t)(uintptr_t)&g_zm_aim.yaw;
    const uint32_t pitch_disp = kViewPitchOffset;
    const uint32_t yaw_disp = kViewYawOffset;
    const uint32_t byte_disp = kViewAngleStateOffset;

    size_t o = 0;
    /* mov byte ptr [eax+0xA44A0], 0 (original instruction). */
    tramp[o++] = 0xC6;
    tramp[o++] = 0x80;
    std::memcpy(tramp + o, &byte_disp, 4);
    o += 4;
    tramp[o++] = 0x00;
    /* cmp dword ptr [active_addr], 0. */
    tramp[o++] = 0x83;
    tramp[o++] = 0x3D;
    std::memcpy(tramp + o, &active_addr, 4);
    o += 4;
    tramp[o++] = 0x00;
    /* je to the final jump (rel8 +22) when inactive. */
    tramp[o++] = 0x74;
    tramp[o++] = 0x16;
    /* mov eax, [pitch_addr]; mov [ebp+0x180], eax. */
    tramp[o++] = 0xA1;
    std::memcpy(tramp + o, &pitch_addr, 4);
    o += 4;
    tramp[o++] = 0x89;
    tramp[o++] = 0x85;
    std::memcpy(tramp + o, &pitch_disp, 4);
    o += 4;
    /* mov eax, [yaw_addr]; mov [ebp+0x184], eax. */
    tramp[o++] = 0xA1;
    std::memcpy(tramp + o, &yaw_addr, 4);
    o += 4;
    tramp[o++] = 0x89;
    tramp[o++] = 0x85;
    std::memcpy(tramp + o, &yaw_disp, 4);
    o += 4;
    /* jmp back to patch_site + 7 (the call instruction). */
    const uintptr_t back = site + kPatchLength;
    int32_t rel_back = (int32_t)((intptr_t)back - (intptr_t)(tramp + o + 5));
    tramp[o++] = 0xE9;
    std::memcpy(tramp + o, &rel_back, 4);
    o += 4;

    /* Patch the game code: E9 rel32 + two NOPs over the 7-byte instruction. */
    DWORD old_protect = 0;
    if (!VirtualProtect((LPVOID)site, kPatchLength, PAGE_EXECUTE_READWRITE, &old_protect)) {
        ZM_LOG_WARN("Aimbot: VirtualProtect failed (%lu)", (unsigned long)GetLastError());
        return false;
    }
    uint8_t patch[kPatchLength];
    patch[0] = 0xE9;
    int32_t rel_site = (int32_t)((intptr_t)tramp - (intptr_t)(site + 5));
    std::memcpy(patch + 1, &rel_site, 4);
    patch[5] = 0x90;
    patch[6] = 0x90;
    std::memcpy((void *)site, patch, sizeof(patch));
    DWORD ignored = 0;
    VirtualProtect((LPVOID)site, kPatchLength, old_protect, &ignored);
    FlushInstructionCache(GetCurrentProcess(), (LPCVOID)site, kPatchLength);

    trampoline_ = tramp;
    hook_ok_ = true;
    ZM_LOG_INFO("Aimbot: camera override hook installed at 0x%08lx (trampoline=%p)",
                (unsigned long)site, tramp);
    std::snprintf(status_, sizeof(status_), "Aimbot ready (hook 0x%08lx)", (unsigned long)site);
    return true;
}

bool Aimbot::init()
{
    g_zm_aim.active = 0;
    if (hook_ok_) {
        return true;
    }
    return install_hook();
}

void Aimbot::clear_override(const char *reason)
{
    g_zm_aim.active = 0;
    target_index_ = -1;
    target_angle_ = 0.0f;
    target_distance_ = 0.0f;
    std::snprintf(status_, sizeof(status_), "%s", reason);
}

void Aimbot::update(const WorldState &world, const ZMConfig &cfg, bool menu_open,
                    bool rmb_down)
{
    const double now = now_seconds();
    double dt = last_time_ > 0.0 ? now - last_time_ : (1.0 / 60.0);
    last_time_ = now;
    if (dt < 0.001) {
        dt = 0.001;
    }
    if (dt > 0.1) {
        dt = 0.1;
    }

    if (!hook_ok_) {
        clear_override("Aimbot unavailable on this game build");
        return;
    }
    if (!cfg.aimbot_enabled) {
        clear_override("Aimbot disabled");
        return;
    }
    if (menu_open) {
        clear_override("Aimbot paused (menu open)");
        return;
    }
    if (!world.valid) {
        clear_override("Waiting for an active match");
        return;
    }
    if (cfg.aimbot_ads_only && !ads_held(rmb_down)) {
        clear_override("Hold ADS to aim (LT / right mouse)");
        return;
    }
    if (world.zombies.empty()) {
        clear_override("No zombies alive");
        return;
    }

    /* The target uses the box-height fraction (head 68%, chest 46%) because
     * the bounding box top sits above the actual zombie head. */
    /* ---- Target selection: smallest angular distance to crosshair. ---- */
    const float fov_limit = (float)cfg.aimbot_fov;
    const float max_dist = (float)cfg.aimbot_max_distance;
    const int target_mode = cfg.aimbot_target_mode; /* 0 crosshair, 1 nearest, 2 lowest HP */
    int best_index = -1;
    float best_angle = 1.0e9f;
    float best_dist = 0.0f;
    int best_health = 0x7FFFFFFF;
    const ZombieInfo *best_zombie = nullptr;

    for (const ZombieInfo &z : world.zombies) {
        if (z.distance > max_dist) {
            continue;
        }
        const Vec3 target = GameWorld::zombie_aim_point(z, cfg.aimbot_head);
        const Vec3 delta = { target.x - world.eye.x, target.y - world.eye.y, target.z - world.eye.z };
        const float len = std::sqrt(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
        if (len < 1.0f) {
            continue;
        }
        const float cos_angle = (delta.x * world.forward.x + delta.y * world.forward.y +
                                 delta.z * world.forward.z) / len;
        const float clamped = std::fmax(-1.0f, std::fmin(1.0f, cos_angle));
        const float angle = std::acos(clamped) * 57.2957795f;
        if (angle > fov_limit) {
            continue;
        }
        bool better = false;
        if (best_index < 0) {
            better = true;
        } else if (target_mode == 1) {
            /* Nearest zombie inside the FOV cone. */
            better = z.distance < best_dist - 0.5f ||
                     (std::fabs(z.distance - best_dist) <= 0.5f && angle < best_angle);
        } else if (target_mode == 2) {
            /* Lowest current health first, then closest to the crosshair. */
            better = z.health < best_health ||
                     (z.health == best_health && angle < best_angle);
        } else {
            /* Default: smallest angular distance to the crosshair. */
            better = angle < best_angle - 0.05f ||
                     (std::fabs(angle - best_angle) <= 0.05f && z.distance < best_dist);
        }
        if (better) {
            best_angle = angle;
            best_dist = z.distance;
            best_health = z.health;
            best_index = z.index;
            best_zombie = &z;
        }
    }

    if (best_index < 0 || best_zombie == nullptr) {
        clear_override("No target inside aim FOV");
        return;
    }

    /* Optional lead prediction: add velocity * lead time to the aim point. */
    Vec3 best_target = GameWorld::zombie_aim_point(*best_zombie, cfg.aimbot_head);
    if (cfg.aimbot_lead_ms > 0.0) {
        const float lead = (float)(cfg.aimbot_lead_ms / 1000.0);
        best_target.x += best_zombie->velocity.x * lead;
        best_target.y += best_zombie->velocity.y * lead;
        best_target.z += best_zombie->velocity.z * lead;
    }

    /* ---- Angular aim math -------------------------------------------------
     * Engine convention (verified against the refdef view matrix):
     *   forward = (cos(pitch)*cos(yaw), cos(pitch)*sin(yaw), -sin(pitch))
     *   pitch positive = looking down, yaw counter-clockwise in 0..360 deg.
     * So the direction vector to the target converts directly:
     *   yaw   = atan2(dy, dx)
     *   pitch = atan2(-dz, horizontal_length)
     */
    const float dx = best_target.x - world.eye.x;
    const float dy = best_target.y - world.eye.y;
    const float dz = best_target.z - world.eye.z;
    float desired_yaw = std::atan2(dy, dx) * 57.2957795f;
    if (desired_yaw < 0.0f) {
        desired_yaw += 360.0f;
    }
    float desired_pitch = std::atan2(-dz, std::sqrt(dx * dx + dy * dy)) * 57.2957795f;

    /* Humanisation wobble: a small random offset refreshed every ~100-170 ms
     * so the lock is never mathematically perfect. */
    if (cfg.aimbot_jitter > 0.001) {
        static double next_jitter_ms = 0.0;
        static float jitter_yaw = 0.0f;
        static float jitter_pitch = 0.0f;
        const double now_ms = now * 1000.0;
        if (now_ms >= next_jitter_ms) {
            const float amp = (float)cfg.aimbot_jitter;
            jitter_yaw = ((float)std::rand() / (float)RAND_MAX * 2.0f - 1.0f) * amp;
            jitter_pitch = ((float)std::rand() / (float)RAND_MAX * 2.0f - 1.0f) * amp * 0.6f;
            next_jitter_ms = now_ms + 90.0 + (double)(std::rand() % 80);
        }
        desired_yaw += jitter_yaw;
        desired_pitch += jitter_pitch;
    }

    const float current_yaw = world.view_yaw;
    const float current_pitch = world.view_pitch;
    const float delta_yaw = wrap_deg(desired_yaw - current_yaw);
    const float delta_pitch = desired_pitch - current_pitch;

    /* Smoothing factor is expressed at 60 Hz; normalise for the actual frame
     * time so the feel stays identical at different frame rates. */
    float alpha = (float)cfg.aimbot_smoothing;
    alpha = std::fmax(0.02f, std::fmin(1.0f, alpha));
    const float step = 1.0f - std::pow(1.0f - alpha, (float)(dt * 60.0));

    float new_yaw = current_yaw + delta_yaw * step;
    if (new_yaw < 0.0f) {
        new_yaw += 360.0f;
    }
    if (new_yaw >= 360.0f) {
        new_yaw -= 360.0f;
    }
    float new_pitch = current_pitch + delta_pitch * step;
    new_pitch = std::fmax(-85.0f, std::fmin(85.0f, new_pitch));

    g_zm_aim.pitch = new_pitch;
    g_zm_aim.yaw = new_yaw;
    g_zm_aim.active = 1;

    target_index_ = best_index;
    target_angle_ = best_angle;
    target_distance_ = best_dist;
    std::snprintf(status_, sizeof(status_), "Locked #%d  |  %.1f deg  |  %.1f m", best_index,
                  best_angle, best_dist * 0.0254f);
}
