/*
 * world.hpp - Live game-world snapshot for the in-game overlay (ESP / aimbot).
 *
 * Resolves the engine's static data addresses with byte-pattern scans (verified
 * against the Collection Edition BlackOps.exe that ships the DLC maps) and
 * reads the client camera and Zombies entity list through safe in-process
 * memory access. Nothing here writes game memory.
 *
 * Struct layout facts (verified live in Kino der Toten and Ascension):
 *   - The cgame client object pointer lives in a static variable resolved by
 *     the refdef pattern. Its fields used here:
 *       +0x8c100  refdef_t (x, y, width, height, fov_x/y, vieworg, view matrix)
 *   - Entity array (g_entities) is a static array of 0x34C-byte entities; the
 *     current entity count is a separate static uint32_t.
 *       +0x018  m_vecPos1   (feet position, vec3)
 *       +0x0BE  m_iEntityType (int16; 16 = ET_ACTOR = zombie, 1 = ET_PLAYER)
 *       +0x110  m_VecPos3   (top-of-bounding-box position, vec3)
 *       +0x184  m_iHealth   (int32)
 *       +0x188  m_iMaximumHealth (int32)
 *   - Entity 0 is the local player.
 */
#ifndef ZM_WORLD_HPP
#define ZM_WORLD_HPP

#include <cstdint>
#include <vector>

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct ZombieInfo {
    int index = 0;       /* g_entities index */
    Vec3 feet;           /* feet position */
    Vec3 head;           /* top of bounding box (for the ESP box top) */
    int health = 0;
    int max_health = 0;
    float distance = 0.0f; /* distance from the camera eye to the body centre */
    Vec3 velocity;          /* units/second from the previous frame (prediction) */
};

struct WorldState {
    bool valid = false;             /* camera + entity list readable this frame */
    Vec3 eye;                       /* camera/view origin (refdef m_vecPos) */
    Vec3 forward{1.0f, 0.0f, 0.0f}; /* camera basis rows from the refdef matrix */
    Vec3 right{0.0f, 1.0f, 0.0f};
    Vec3 up{0.0f, 0.0f, 1.0f};
    float fov_x = 0.849f;           /* tan(half horizontal FOV) */
    float fov_y = 0.478f;           /* tan(half vertical FOV) */
    int screen_w = 0;
    int screen_h = 0;
    float view_pitch = 0.0f;        /* derived from forward; positive = down */
    float view_yaw = 0.0f;          /* derived from forward; 0..360 */
    std::vector<ZombieInfo> zombies;
};

/* Project a world-space point through a previously captured snapshot.
 * Returns false when the point is behind the camera or the snapshot is not
 * valid. Shared by GameWorld and the ESP renderer. */
bool project_to_screen(const WorldState &state, const Vec3 &point, float &sx, float &sy);

class GameWorld {
public:
    /* Resolve the static addresses with byte-pattern scans. Returns true when
     * every pattern is found; safe to call once during overlay init. */
    bool resolve();
    bool resolved() const { return resolved_; }

    /* Refresh the snapshot from live game memory. Cheap enough to run every
     * rendered frame: only entity headers/actors are touched after a cached
     * readability check of the entity array range. */
    void update();

    const WorldState &state() const { return state_; }

    /* Project a world-space point through the current camera. Returns false
     * when the point is behind the camera or the snapshot is not valid. */
    bool world_to_screen(const Vec3 &point, float &sx, float &sy) const;

    /* Aim target for a zombie: head (upper torso/head sphere) or chest. Uses
     * the feet position so the target stays on the body centre line. */
    static Vec3 zombie_aim_point(const ZombieInfo &zombie, bool head);

private:
    bool resolved_ = false;
    uintptr_t entity_list_ = 0;    /* g_entities array base */
    uintptr_t entity_count_ = 0;   /* uint32_t entity count address */
    uintptr_t refdef_ptr_var_ = 0; /* static pointer variable -> cgame object */
    uintptr_t refdef_offset_ = 0;  /* refdef offset inside the cgame object */

    /* Cached range validation for the entity array (count or once per second). */
    uint32_t validated_count_ = 0;
    uint64_t validated_tick_ = 0;
    bool range_ok_ = false;

    /* Previous feet positions per tracked zombie index for velocity/lead. */
    struct VelocityTrack {
        int index = -1;
        Vec3 feet;
    };
    static const int kMaxVelocityTracks = 128;
    VelocityTrack velocity_tracks_[128] = {};
    int velocity_track_count_ = 0;
    uint64_t last_update_tick_ = 0;

    WorldState state_;
};

#endif /* ZM_WORLD_HPP */
