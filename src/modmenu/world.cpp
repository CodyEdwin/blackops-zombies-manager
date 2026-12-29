/*
 * world.cpp - Live camera/entity snapshot and world-to-screen projection.
 */
#include "world.hpp"

#include <windows.h>

#include "log.hpp"
#include "memory.hpp"

#include <cmath>
#include <cstring>

namespace {

/* Byte patterns from the BO1 engine (verified unique in both the legacy 2010
 * build and the Collection Edition build that ships the DLC maps). */
const char *const kEntityListPattern = "BE ? ? ? ? 7E 3A";
const char *const kEntityCountPattern = "03 F1 A3 ? ? ? ?";
const char *const kRefdefPtrPattern = "8B 11 A1 ? ? ? ? 89 90 ? ? ? ?";
const char *const kRefdefOffsetPattern = "55 89 90 ? ? ? ?";

/* Entity layout (see world.hpp). */
constexpr uint32_t kEntitySize = 0x34C;
constexpr uint32_t kEntityPos1 = 0x018;
constexpr uint32_t kEntityType = 0x0BE;
constexpr uint32_t kEntityPos3 = 0x110;
constexpr uint32_t kEntityHealth = 0x184;
constexpr uint32_t kEntityMaxHealth = 0x188;
constexpr int16_t kEntityTypeActor = 16; /* ET_ACTOR = zombie */
constexpr uint32_t kMaxEntities = 4096;
constexpr size_t kMaxZombiesTracked = 64;

/* refdef_t fields relative to the refdef base inside the cgame object. */
constexpr uint32_t kRefdefWidth = 0x08;
constexpr uint32_t kRefdefHeight = 0x0C;
constexpr uint32_t kRefdefFov = 0x10;
constexpr uint32_t kRefdefViewOrg = 0x20;
constexpr uint32_t kRefdefViewMatrix = 0x34;
constexpr uint32_t kRefdefHeaderBytes = 0x58; /* covers through the matrix */

float length3(const Vec3 &v)
{
    return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
}

float dot3(const Vec3 &a, const Vec3 &b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

Vec3 subtract3(const Vec3 &a, const Vec3 &b)
{
    return Vec3{ a.x - b.x, a.y - b.y, a.z - b.z };
}

bool finite3(const Vec3 &v)
{
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

/* Read the absolute 32-bit immediate embedded in an instruction at match+disp. */
bool read_imm32(uintptr_t match, size_t disp_offset, uintptr_t &out)
{
    uint32_t value = 0;
    if (!mem::read(match + disp_offset, value)) {
        return false;
    }
    out = (uintptr_t)value;
    return out != 0;
}

/* Validate a camera basis: each row must be approximately unit length. */
bool basis_valid(const Vec3 &a, const Vec3 &b, const Vec3 &c)
{
    const float la = length3(a);
    const float lb = length3(b);
    const float lc = length3(c);
    return la > 0.5f && la < 1.5f && lb > 0.5f && lb < 1.5f && lc > 0.5f && lc < 1.5f;
}

} /* namespace */

bool GameWorld::resolve()
{
    resolved_ = false;
    entity_list_ = 0;
    entity_count_ = 0;
    refdef_ptr_var_ = 0;
    refdef_offset_ = 0;

    const uintptr_t ent_list = mem::pattern_scan(kEntityListPattern);
    const uintptr_t ent_count = mem::pattern_scan(kEntityCountPattern);
    const uintptr_t rd_ptr = mem::pattern_scan(kRefdefPtrPattern);
    const uintptr_t rd_off = mem::pattern_scan(kRefdefOffsetPattern);
    if (ent_list == 0 || ent_count == 0 || rd_ptr == 0 || rd_off == 0) {
        ZM_LOG_WARN("World: required patterns missing (list=%p count=%p refdef=%p/%p)",
                    (void *)ent_list, (void *)ent_count, (void *)rd_ptr, (void *)rd_off);
        return false;
    }

    /* g_entities base is the immediate of `mov esi, <array>`; count is stored
     * by `mov [count_addr], eax`; the refdef pointer variable is loaded by
     * `mov eax, [ptr_var]` and the refdef displacement is the store offset
     * minus 8 (matching the field layout used by the engine's setup code). */
    uintptr_t list_base = 0;
    uintptr_t count_addr = 0;
    uintptr_t ptr_var = 0;
    uintptr_t disp = 0;
    if (!read_imm32(ent_list, 1, list_base) || !read_imm32(ent_count, 3, count_addr) ||
        !read_imm32(rd_ptr, 3, ptr_var) || !read_imm32(rd_off, 3, disp)) {
        ZM_LOG_WARN("World: could not decode pattern immediates");
        return false;
    }
    if (disp < 8) {
        return false;
    }
    entity_list_ = list_base;
    entity_count_ = count_addr;
    refdef_ptr_var_ = ptr_var;
    refdef_offset_ = disp - 8;
    resolved_ = entity_list_ != 0 && entity_count_ != 0 && refdef_ptr_var_ != 0;
    if (resolved_) {
        ZM_LOG_INFO("World resolved: entities=%08lx count=%08lx refdef=%08lx+%lx",
                    (unsigned long)entity_list_, (unsigned long)entity_count_,
                    (unsigned long)refdef_ptr_var_, (unsigned long)refdef_offset_);
    }
    return resolved_;
}

void GameWorld::update()
{
    state_.valid = false;
    state_.zombies.clear();
    if (!resolved_) {
        return;
    }

    uint32_t count = 0;
    uintptr_t client = 0;
    if (!mem::read(entity_count_, count) || count == 0 || count > kMaxEntities ||
        !mem::read(refdef_ptr_var_, client) || client < 0x10000) {
        return;
    }

    /* Read the refdef header (dimensions, FOV, view origin and view basis). */
    uint8_t header[kRefdefHeaderBytes];
    const uintptr_t refdef = client + refdef_offset_;
    if (!mem::read_bytes(refdef, header, sizeof(header))) {
        return;
    }
    int32_t width = 0;
    int32_t height = 0;
    float fov_x = 0.0f;
    float fov_y = 0.0f;
    Vec3 eye;
    float matrix[9];
    std::memcpy(&width, header + kRefdefWidth, sizeof(width));
    std::memcpy(&height, header + kRefdefHeight, sizeof(height));
    std::memcpy(&fov_x, header + kRefdefFov, sizeof(fov_x));
    std::memcpy(&fov_y, header + kRefdefFov + 4, sizeof(fov_y));
    std::memcpy(&eye, header + kRefdefViewOrg, sizeof(eye));
    std::memcpy(matrix, header + kRefdefViewMatrix, sizeof(matrix));

    /* Reject menu/loading states where the renderer has not filled the refdef. */
    if (width < 320 || width > 7680 || height < 200 || height > 4320 ||
        !(fov_x > 0.05f && fov_x < 10.0f) || !(fov_y > 0.05f && fov_y < 10.0f) ||
        !finite3(eye)) {
        return;
    }
    const Vec3 forward{ matrix[0], matrix[1], matrix[2] };
    const Vec3 right{ matrix[3], matrix[4], matrix[5] };
    const Vec3 up{ matrix[6], matrix[7], matrix[8] };
    if (!basis_valid(forward, right, up)) {
        return;
    }

    state_.eye = eye;
    state_.forward = forward;
    state_.right = right;
    state_.up = up;
    state_.fov_x = fov_x;
    state_.fov_y = fov_y;
    state_.screen_w = width;
    state_.screen_h = height;
    state_.view_yaw = std::atan2(forward.y, forward.x) * 57.2957795f;
    if (state_.view_yaw < 0.0f) {
        state_.view_yaw += 360.0f;
    }
    state_.view_pitch = std::asin(std::fmax(-1.0f, std::fmin(1.0f, -forward.z))) * 57.2957795f;

    /* Validate the entity array range; re-check when the count changes or at
     * most once per second (the array is a static BSS block, so it rarely
     * moves while a map is loaded). */
    const uint64_t now = GetTickCount64();
    if (count != validated_count_ || now - validated_tick_ > 1000) {
        validated_count_ = count;
        validated_tick_ = now;
        range_ok_ = mem::is_readable(entity_list_, (size_t)count * kEntitySize);
    }
    if (!range_ok_) {
        return;
    }

    /* Frame delta for zombie velocity (aim prediction / lead). */
    float track_dt = 0.0f;
    if (last_update_tick_ != 0 && now > last_update_tick_) {
        track_dt = (float)(now - last_update_tick_) / 1000.0f;
        if (track_dt < 0.002f || track_dt > 0.25f) {
            track_dt = 0.0f;
        }
    }
    last_update_tick_ = now;
    bool track_seen[kMaxVelocityTracks] = {};

    const uint8_t *base = reinterpret_cast<const uint8_t *>(entity_list_);
    const Vec3 zero{ 0.0f, 0.0f, 0.0f };
    (void)zero;
    for (uint32_t i = 0; i < count && state_.zombies.size() < kMaxZombiesTracked; ++i) {
        const uint8_t *entity = base + (size_t)i * kEntitySize;
        int16_t type = 0;
        std::memcpy(&type, entity + kEntityType, sizeof(type));
        if (type != kEntityTypeActor) {
            continue;
        }
        int32_t health = 0;
        int32_t max_health = 0;
        std::memcpy(&health, entity + kEntityHealth, sizeof(health));
        std::memcpy(&max_health, entity + kEntityMaxHealth, sizeof(max_health));
        if (health <= 0) {
            continue;
        }
        ZombieInfo zombie;
        zombie.index = (int)i;
        std::memcpy(&zombie.feet, entity + kEntityPos1, sizeof(Vec3));
        std::memcpy(&zombie.head, entity + kEntityPos3, sizeof(Vec3));
        if (!finite3(zombie.feet) || !finite3(zombie.head)) {
            continue;
        }
        zombie.health = health;
        zombie.max_health = max_health > 0 ? max_health : health;

        /* Velocity from the previous frame's feet position (per entity index). */
        int slot = -1;
        for (int t = 0; t < velocity_track_count_; ++t) {
            if (velocity_tracks_[t].index == (int)i) {
                slot = t;
                break;
            }
        }
        if (slot >= 0) {
            if (track_dt > 0.0f) {
                Vec3 v;
                v.x = (zombie.feet.x - velocity_tracks_[slot].feet.x) / track_dt;
                v.y = (zombie.feet.y - velocity_tracks_[slot].feet.y) / track_dt;
                v.z = (zombie.feet.z - velocity_tracks_[slot].feet.z) / track_dt;
                const float speed = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
                if (std::isfinite(speed) && speed <= 2500.0f) {
                    zombie.velocity = v;
                }
            }
            velocity_tracks_[slot].feet = zombie.feet;
            track_seen[slot] = true;
        } else if (velocity_track_count_ < kMaxVelocityTracks) {
            slot = velocity_track_count_++;
            velocity_tracks_[slot].index = (int)i;
            velocity_tracks_[slot].feet = zombie.feet;
            track_seen[slot] = true;
        }

        const Vec3 body = zombie_aim_point(zombie, false);
        zombie.distance = length3(subtract3(body, eye));
        if (!std::isfinite(zombie.distance) || zombie.distance > 6000.0f) {
            continue;
        }
        state_.zombies.push_back(zombie);
    }
    /* Drop velocity tracks for zombies that are no longer alive. */
    int keep = 0;
    for (int t = 0; t < velocity_track_count_; ++t) {
        if (track_seen[t]) {
            if (keep != t) {
                velocity_tracks_[keep] = velocity_tracks_[t];
            }
            keep++;
        }
    }
    velocity_track_count_ = keep;
    state_.valid = true;
}

Vec3 GameWorld::zombie_aim_point(const ZombieInfo &zombie, bool head)
{
    /* The bounding box (feet -> m_VecPos3 top) is ~73 units tall and the top
     * edge includes padding above the model. Measured from a live ADS lock
     * screenshot, the visible face centre sits ~68% of the way up the box and
     * the torso centre ~46%; aiming at a fixed +64 hit the top edge/hairline
     * above the head. Use the box height fraction so crouched/crawling
     * zombies scale too, keeping x/y on the feet centre line. */
    float height = zombie.head.z - zombie.feet.z;
    if (!(height > 8.0f)) {
        height = 8.0f;
    }
    Vec3 point = zombie.feet;
    point.z += height * (head ? 0.68f : 0.46f);
    return point;
}

bool project_to_screen(const WorldState &state, const Vec3 &point, float &sx, float &sy)
{
    if (!state.valid) {
        return false;
    }
    const Vec3 delta = subtract3(point, state.eye);
    const float tx = dot3(delta, state.right);
    const float ty = dot3(delta, state.up);
    const float tz = dot3(delta, state.forward);
    if (tz < 0.1f) {
        return false; /* behind the camera */
    }
    const float cx = (float)state.screen_w * 0.5f;
    const float cy = (float)state.screen_h * 0.5f;
    sx = cx * (1.0f - (tx / state.fov_x) / tz);
    sy = cy * (1.0f - (ty / state.fov_y) / tz);
    return true;
}

bool GameWorld::world_to_screen(const Vec3 &point, float &sx, float &sy) const
{
    return project_to_screen(state_, point, sx, sy);
}
