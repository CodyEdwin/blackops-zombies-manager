/*
 * aimbot.hpp - Solo/offline Zombies aim assist driven by the overlay.
 *
 * Target selection follows the classic pipeline: filter to alive ET_ACTOR
 * zombies inside the configured distance and aiming cone, score by angular
 * distance to the crosshair, then smooth the camera angles toward the target.
 *
 * Camera control uses a small in-process code hook:
 *   The engine's per-frame camera setup copies the view pitch/yaw from the
 *   cgame view struct (view + 0x180/0x184) into the rendered view angles.
 *   We replace the prologue of that setup block with a jump to a trampoline
 *   that, while an aim override is active, stores our desired pitch/yaw into
 *   the view struct right before the engine computes the refdef/camera. This
 *   is race-free with mouse/controller input because the engine's own view
 *   update runs earlier in the frame and the camera setup always reads the
 *   final value afterwards. When the override is inactive the trampoline
 *   executes the original instructions unchanged.
 *
 * The hook pattern is verified unique in the Collection Edition build that
 * ships with the DLC maps. On an unknown build the aimbot reports unavailable
 * instead of guessing addresses.
 */
#ifndef ZM_AIMBOT_HPP
#define ZM_AIMBOT_HPP

#include <windows.h>
#include <cstdint>

#include "config.hpp"
#include "world.hpp"

/* Shared between the overlay/aimbot and the injected camera trampoline.
 * Written by Aimbot::update() before Present returns; read by the game's
 * render thread (same thread in Wine's single-threaded D3D9 present, but the
 * volatile qualifiers also keep the compiler from reordering the stores). */
struct AimOverride {
    volatile uint32_t active; /* 0 = passthrough, nonzero = override angles */
    volatile float pitch;     /* degrees, positive = looking down */
    volatile float yaw;       /* degrees, 0..360 */
    volatile uint32_t reserved;
};
extern AimOverride g_zm_aim;

class Aimbot {
public:
    /* Install the camera override hook. Returns true on success. */
    bool init();
    bool available() const { return hook_ok_; }

    /* Per-frame update (called from the overlay Present hook, even while the
     * lobby is closed). Writes the shared aim override when a target is
     * locked; clears it otherwise. rmb_down is the right-mouse state tracked
     * from the game window's own messages (reliable under Wine, unlike
     * GetAsyncKeyState which can go stale). */
    void update(const WorldState &world, const ZMConfig &cfg, bool menu_open, bool rmb_down);

    /* Human-readable status for the Aimbot menu page. */
    const char *status_text() const { return status_; }
    /* Diagnostic accessors. */
    bool active() const { return g_zm_aim.active != 0; }
    int target_index() const { return target_index_; }

private:
    bool hook_ok_ = false;
    uintptr_t patch_site_ = 0;
    void *trampoline_ = nullptr;

    int target_index_ = -1;
    float target_angle_ = 0.0f;
    float target_distance_ = 0.0f;
    double last_time_ = 0.0;
    char status_[160] = "Aimbot disabled";

    bool install_hook();
    void clear_override(const char *reason);
    static bool ads_held(bool rmb_down);
};

#endif /* ZM_AIMBOT_HPP */
