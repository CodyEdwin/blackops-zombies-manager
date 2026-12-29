/*
 * chams.cpp - Runtime character-texture learning, flat-colour palette and
 * diagnostics for the chams draw hook.
 */
#include "chams.hpp"

#include "log.hpp"

#include <cstdio>
#include <cstring>

namespace chams {

namespace {

struct ColorDef {
    const char *name;
    D3DCOLOR visible;
    D3DCOLOR hidden;
};

/* ARGB (0xAARRGGBB) pairs: visible = depth-tested pass, hidden = through-walls pass. */
const ColorDef kColors[] = {
    { "Red", 0xFFFF2020u, 0xFFA01818u },
    { "Green", 0xFF20FF40u, 0xFF168A28u },
    { "Blue", 0xFF3080FFu, 0xFF1A4AA0u },
    { "Cyan", 0xFF20E0E0u, 0xFF168080u },
    { "Magenta", 0xFFFF30D0u, 0xFF901878u },
    { "Yellow", 0xFFFFE020u, 0xFFA09018u },
    { "Orange", 0xFFFF8020u, 0xFFA04C12u },
    { "White", 0xFFFFFFFFu, 0xFFB0B0B0u },
};
constexpr int kColorCount = (int)(sizeof(kColors) / sizeof(kColors[0]));

/*
 * Heuristic thresholds (tuned against live draw captures):
 *   - zombies: ~130-210 small stride-32 draws on one atlas texture / frame
 *   - props  : carpets / handrails / railings peaked around 78-90 draws
 * The gap is narrow, so confirmation across frames and the gameplay gate do
 * most of the heavy lifting.
 */
constexpr int kMinSmallDraws = 108;  /* qualified frame needs >= this many */
constexpr int kMinRatioPct = 75;     /* ... and >= this % of the texture's draws */
constexpr int kConfirmFrames = 3;    /* consecutive qualified frames to learn */

/* Per-frame statistics table (open addressing, cleared every end_frame). */
struct TexStat {
    const void *texture;
    int total;
    int small32;
};
constexpr int kStatSlots = 1024;
TexStat g_stats[kStatSlots];

/* Pending candidates waiting for confirmation across consecutive frames. */
struct Pending {
    const void *texture;
    int streak;
    unsigned long last_frame;
};
constexpr int kPendingMax = 64;
Pending g_pending[kPendingMax];

/* Snapshot of the top candidates of the last frame (diagnostics only). */
struct TopEntry {
    const void *texture;
    int total;
    int small32;
    int qualified;
    int streak;
    int learned;
};
constexpr int kTopMax = 8;
TopEntry g_top[kTopMax];
int g_top_count = 0;

constexpr int kLearnedMax = 32;
const void *g_learned[kLearnedMax] = {};
int g_learned_count = 0;

bool g_enabled = false;
bool g_through_walls = true;
int g_color = 0;
bool g_gameplay = false;
unsigned long g_frame = 0;
unsigned long g_last_log_frame = 0;

int stat_slot(const void *texture)
{
    uintptr_t h = reinterpret_cast<uintptr_t>(texture);
    h ^= h >> 16;
    h *= 0x45d9f3bu;
    h ^= h >> 16;
    return (int)(h & (kStatSlots - 1));
}

bool is_learned(const void *texture)
{
    for (int k = 0; k < g_learned_count; ++k) {
        if (g_learned[k] == texture) {
            return true;
        }
    }
    return false;
}

Pending *pending_find(const void *texture)
{
    for (int i = 0; i < kPendingMax; ++i) {
        if (g_pending[i].texture == texture) {
            return &g_pending[i];
        }
    }
    return nullptr;
}

Pending *pending_get(const void *texture)
{
    Pending *p = pending_find(texture);
    if (p != nullptr) {
        return p;
    }
    /* Reuse an empty or stale slot (not seen for 120 frames). */
    for (int i = 0; i < kPendingMax; ++i) {
        if (g_pending[i].texture == nullptr ||
            g_frame - g_pending[i].last_frame > 120) {
            g_pending[i].texture = texture;
            g_pending[i].streak = 0;
            g_pending[i].last_frame = g_frame;
            return &g_pending[i];
        }
    }
    return nullptr;
}

void clear_stats()
{
    std::memset(g_stats, 0, sizeof(g_stats));
}

void clear_pending()
{
    std::memset(g_pending, 0, sizeof(g_pending));
}

/* Build the diagnostics snapshot from this frame's stats and log the top
 * textures every ~3 seconds so threshold tuning can be done from the log. */
void snapshot_top()
{
    g_top_count = 0;
    for (int i = 0; i < kStatSlots; ++i) {
        const TexStat &s = g_stats[i];
        if (s.texture == nullptr || s.small32 <= 0) {
            continue;
        }
        TopEntry e;
        e.texture = s.texture;
        e.total = s.total;
        e.small32 = s.small32;
        e.qualified = (s.small32 >= kMinSmallDraws &&
                       s.small32 * 100 >= s.total * kMinRatioPct)
                          ? 1
                          : 0;
        const Pending *p = pending_find(s.texture);
        e.streak = (p != nullptr && p->last_frame == g_frame) ? p->streak : 0;
        e.learned = is_learned(s.texture) ? 1 : 0;
        /* Insertion sort, descending by small32 (kTopMax is tiny). */
        int pos = g_top_count;
        if (pos < kTopMax) {
            g_top_count++;
        } else {
            if (e.small32 <= g_top[kTopMax - 1].small32) {
                continue;
            }
            pos = kTopMax - 1;
        }
        while (pos > 0 && g_top[pos - 1].small32 < e.small32) {
            g_top[pos] = g_top[pos - 1];
            pos--;
        }
        g_top[pos] = e;
    }

    if (g_enabled && g_frame - g_last_log_frame >= 180) {
        g_last_log_frame = g_frame;
        char line[512];
        size_t off = 0;
        for (int i = 0; i < g_top_count && i < 5 && off + 64 < sizeof(line); ++i) {
            const TopEntry &e = g_top[i];
            off += (size_t)std::snprintf(line + off, sizeof(line) - off,
                                         "%s%p s32=%d tot=%d q=%d st=%d%s",
                                         i == 0 ? "" : " | ", e.texture, e.small32,
                                         e.total, e.qualified, e.streak,
                                         e.learned ? " L" : "");
        }
        line[off] = '\0';
        ZM_LOG_INFO("Chams top (gameplay=%d learned=%d): %s", g_gameplay ? 1 : 0,
                    g_learned_count, off > 0 ? line : "(none)");
    }
}

} /* namespace */

int color_count()
{
    return kColorCount;
}

const char *color_name(int index)
{
    if (index < 0 || index >= kColorCount) {
        index = 0;
    }
    return kColors[index].name;
}

void configure(bool enabled, int color_index, bool through_walls)
{
    g_enabled = enabled;
    g_through_walls = through_walls;
    if (color_index < 0) {
        color_index = 0;
    }
    if (color_index >= kColorCount) {
        color_index = kColorCount - 1;
    }
    g_color = color_index;
}

bool enabled()
{
    return g_enabled;
}

bool through_walls()
{
    return g_through_walls;
}

D3DCOLOR visible_color()
{
    return kColors[g_color].visible;
}

D3DCOLOR hidden_color()
{
    return kColors[g_color].hidden;
}

void set_gameplay(bool active)
{
    if (active != g_gameplay) {
        /* Entering or leaving gameplay invalidates any partial streak. */
        g_gameplay = active;
        for (int i = 0; i < kPendingMax; ++i) {
            g_pending[i].streak = 0;
        }
    }
}

bool gameplay()
{
    return g_gameplay;
}

void observe_draw(const void *texture, unsigned stride, unsigned vertices, unsigned prims)
{
    if (!g_enabled || texture == nullptr) {
        return;
    }
    int slot = stat_slot(texture);
    for (int i = 0; i < kStatSlots; ++i) {
        TexStat &s = g_stats[(slot + i) & (kStatSlots - 1)];
        if (s.texture == nullptr) {
            s.texture = texture;
            s.total = 0;
            s.small32 = 0;
        }
        if (s.texture == texture) {
            s.total++;
            if (stride == 32 && prims > 0 && prims <= 1200 && vertices <= 4000) {
                s.small32++;
            }
            return;
        }
    }
}

void end_frame()
{
    g_frame++;
    if (!g_enabled) {
        g_top_count = 0;
        if (g_learned_count > 0 || g_stats[0].texture != nullptr) {
            clear_stats();
        }
        return;
    }

    /* 1. Promote qualified textures through the confirmation streak. */
    for (int i = 0; i < kStatSlots; ++i) {
        const TexStat &s = g_stats[i];
        if (s.texture == nullptr) {
            continue;
        }
        const bool qualified = s.small32 >= kMinSmallDraws &&
                               s.small32 * 100 >= s.total * kMinRatioPct;
        if (!qualified || !g_gameplay || is_learned(s.texture)) {
            continue;
        }
        Pending *p = pending_get(s.texture);
        if (p == nullptr) {
            continue;
        }
        if (p->last_frame == g_frame - 1) {
            p->streak++;
        } else {
            p->streak = 1;
        }
        p->last_frame = g_frame;
        if (p->streak >= kConfirmFrames && g_learned_count < kLearnedMax) {
            g_learned[g_learned_count++] = s.texture;
            ZM_LOG_INFO("Chams: learned character texture %p (draws=%d small32=%d "
                        "streak=%d frame=%lu)",
                        s.texture, s.total, s.small32, p->streak, g_frame);
        }
    }

    /* 2. Snapshots/logging before the per-frame stats are cleared. */
    snapshot_top();

    clear_stats();
}

int learned_count()
{
    return g_learned_count;
}

const void *learned_texture(int index)
{
    if (index < 0 || index >= g_learned_count) {
        return nullptr;
    }
    return g_learned[index];
}

bool is_target(const void *texture)
{
    if (texture == nullptr) {
        return false;
    }
    return is_learned(texture);
}

void reset()
{
    clear_stats();
    clear_pending();
    std::memset(g_top, 0, sizeof(g_top));
    g_top_count = 0;
    std::memset(g_learned, 0, sizeof(g_learned));
    g_learned_count = 0;
    g_last_log_frame = 0;
}

void describe_candidates(char *buf, size_t size)
{
    if (buf == nullptr || size == 0) {
        return;
    }
    size_t off = 0;
    buf[0] = '\0';
    for (int i = 0; i < g_top_count && i < 6 && off + 48 < size; ++i) {
        const TopEntry &e = g_top[i];
        off += (size_t)std::snprintf(buf + off, size - off,
                                     "%s%p s32=%d tot=%d q=%d st=%d%s",
                                     i == 0 ? "" : " | ", e.texture, e.small32, e.total,
                                     e.qualified, e.streak, e.learned ? " L" : "");
    }
    if (off == 0) {
        std::snprintf(buf, size, "(none)");
    }
}

} /* namespace chams */
