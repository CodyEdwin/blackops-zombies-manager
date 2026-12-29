/*
 * jump_boost.cpp - Super jump via a one-shot origin-Z impulse on takeoff.
 */
#include "jump_boost.hpp"

#include "log.hpp"
#include "memory.hpp"

#include <windows.h>
#include <cmath>

namespace {

/* Natural jump values sampled live from the local playerState:
 * standing vz ~ 0 with a steady origin Z, takeoff vz = 173..285, and the
 * natural apex about 65-76 units above the start height. */
constexpr float kGroundMaxVz = 20.0f;
constexpr float kGroundMaxDz = 0.05f;
constexpr int kGroundFrames = 3;
constexpr float kTakeoffMinVz = 120.0f;
constexpr float kNaturalJumpRise = 75.0f;
constexpr float kMaxExtraRise = 600.0f; /* 4.0x ceiling */

} /* namespace */

void JumpBoost::attach(uintptr_t player_state_base)
{
    pstate_ = player_state_base;
    prev_z_ = 0.0f;
    prev_vz_ = 0.0f;
    have_prev_ = false;
    ground_frames_ = 0;
    last_log_ms_ = 0;
}

void JumpBoost::apply(double mult)
{
    if (pstate_ == 0 || !std::isfinite(mult)) {
        return;
    }
    if (mult < 1.0) {
        mult = 1.0;
    }
    if (mult > 4.0) {
        mult = 4.0;
    }

    float z = 0.0f;
    float vz = 0.0f;
    if (!mem::read(pstate_ + kOriginOffset + 8, z) ||
        !mem::read(pstate_ + kVelocityOffset + 8, vz) ||
        !std::isfinite(z) || !std::isfinite(vz)) {
        have_prev_ = false;
        ground_frames_ = 0;
        return;
    }
    if (!have_prev_) {
        prev_z_ = z;
        prev_vz_ = vz;
        have_prev_ = true;
        ground_frames_ = 0;
        return;
    }

    if (mult > 1.001 && ground_frames_ >= kGroundFrames &&
        prev_vz_ <= kGroundMaxVz && vz >= kTakeoffMinVz) {
        /* Takeoff edge after a confirmed standing streak: lift the player by
         * the extra height as a one-shot origin-Z write. */
        float extra = (float)((mult - 1.0) * (double)kNaturalJumpRise);
        if (extra > kMaxExtraRise) {
            extra = kMaxExtraRise;
        }
        float origin[3] = { 0.0f, 0.0f, 0.0f };
        if (mem::read_bytes(pstate_ + kOriginOffset, origin, sizeof(origin)) &&
            std::isfinite(origin[2])) {
            origin[2] += extra;
            if (mem::write_bytes(pstate_ + kOriginOffset, origin, sizeof(origin))) {
                const uint64_t now = GetTickCount64();
                if (now - last_log_ms_ >= 400) {
                    ZM_LOG_INFO("Super jump: launch vz=%.0f, origin z %.1f -> %.1f (+%.0f, %.2fx)",
                                vz, origin[2] - extra, origin[2], extra, mult);
                    last_log_ms_ = now;
                }
                z = origin[2];
            }
        }
        ground_frames_ = 0;
    } else if (std::fabs(z - prev_z_) <= kGroundMaxDz &&
               std::fabs(vz) <= kGroundMaxVz) {
        if (ground_frames_ < 1000) {
            ground_frames_++;
        }
    } else {
        ground_frames_ = 0;
    }

    prev_z_ = z;
    prev_vz_ = vz;
}
