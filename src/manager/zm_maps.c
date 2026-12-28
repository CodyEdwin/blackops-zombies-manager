/*
 * zm_maps.c - Registry of Zombies maps known to the manager.
 */
#include "zm_maps.h"
#include "zm_actions.h"

#include <string.h>

typedef struct KnownMap {
    const char *id;
    const char *title;
    const char *description;
    const char *zone_file;
    const char *pack;
    gboolean    dlc;
} KnownMap;

/*
 * Base maps shipped with every PC copy of Black Ops, followed by the known DLC
 * maps. Zone file names follow the retail install layout (zone/Common).
 */
static const KnownMap ZM_KNOWN_MAPS[] = {
    /* Base maps */
    { "zombie_theater", "Kino der Toten",
      "The classic theater premiere. Stage, alley, teleporter and Pack-a-Punch.",
      "zombie_theater.ff", "Base", FALSE },
    { "zombie_pentagon", "Five",
      "The Pentagon war room with JFK, Nixon, McNamara and Castro.",
      "zombie_pentagon.ff", "Base", FALSE },
    { "zombietron", "Dead Ops Arcade",
      "Top-down twin-stick arcade zombie action.",
      "zombietron.ff", "Base", FALSE },

    /* Known DLC maps (detected only when installed) */
    { "zombie_cosmodrome", "Ascension",
      "Soviet cosmodrome with lunar landers, monkeys and Gersh devices.",
      "zombie_cosmodrome.ff", "DLC · First Strike", TRUE },
    { "zombie_cod5_prototype", "Nacht der Untoten",
      "The original bunker map, remastered in the Rezurrection pack.",
      "zombie_cod5_prototype.ff", "DLC · Rezurrection", TRUE },
    { "zombie_cod5_asylum", "Verrückt",
      "The asylum map with electro-shock defenses.",
      "zombie_cod5_asylum.ff", "DLC · Rezurrection", TRUE },
    { "zombie_cod5_sumpf", "Shi No Numa",
      "Imperial Japanese swamp with Hellhounds and the Wunderwaffe.",
      "zombie_cod5_sumpf.ff", "DLC · Rezurrection", TRUE },
    { "zombie_cod5_factory", "Der Riese",
      "The Waffenfabrik with teleporters and the Pack-a-Punch machine.",
      "zombie_cod5_factory.ff", "DLC · Rezurrection", TRUE },
    /* Call of the Dead ships as zombie_coast.ff on PC (its internal name). */
    { "zombie_coast", "Call of the Dead",
      "Frozen Siberian lighthouse with George A. Romero and scavenger hunts.",
      "zombie_coast.ff", "DLC · Escalation", TRUE },
    { "zombie_temple", "Shangri-La",
      "Jungle temple with minecarts, monkeys and the focusing stone.",
      "zombie_temple.ff", "DLC · Annihilation", TRUE },
    { "zombie_moon", "Moon",
      "Lunar base with low gravity, excavators and the Easter egg.",
      "zombie_moon.ff", "DLC · Rezurrection", TRUE }
};

#define ZM_KNOWN_MAP_COUNT \
    ((int)(sizeof(ZM_KNOWN_MAPS) / sizeof(ZM_KNOWN_MAPS[0])))

static void map_info_free(gpointer data)
{
    ZmMapInfo *info = data;
    if (info == NULL) {
        return;
    }
    g_free(info->id);
    g_free(info->title);
    g_free(info->description);
    g_free(info->zone_file);
    g_free(info->pack);
    g_free(info);
}

static ZmMapInfo *map_info_new(const char *id, const char *title,
                               const char *description, const char *zone_file,
                               const char *pack, gboolean dlc, gboolean builtin)
{
    ZmMapInfo *m = g_new0(ZmMapInfo, 1);
    m->id = g_strdup(id);
    m->title = g_strdup(title);
    m->description = g_strdup(description);
    m->zone_file = g_strdup(zone_file);
    m->pack = g_strdup(pack);
    m->dlc = dlc;
    m->installed = FALSE;
    m->builtin = builtin;
    return m;
}

/* Turn "zombie_custom_map" into "Custom Map" for detected files. */
static char *prettify_map_id(const char *id)
{
    const char *base = id;
    if (g_str_has_prefix(base, "zombie_")) {
        base += strlen("zombie_");
    } else if (g_str_has_prefix(base, "zombietron_")) {
        base += strlen("zombietron_");
    }
    char **parts = g_strsplit(base, "_", -1);
    GString *out = g_string_new(NULL);
    for (int i = 0; parts != NULL && parts[i] != NULL; ++i) {
        if (*parts[i] == '\0') {
            continue;
        }
        if (out->len > 0) {
            g_string_append_c(out, ' ');
        }
        char *word = g_strdup(parts[i]);
        if (word[0] != '\0') {
            word[0] = g_ascii_toupper(word[0]);
        }
        g_string_append(out, word);
        g_free(word);
    }
    g_strfreev(parts);
    if (out->len == 0) {
        g_string_append(out, id);
    }
    return g_string_free(out, FALSE);
}

ZmMapRegistry *zm_maps_new(void)
{
    ZmMapRegistry *reg = g_new0(ZmMapRegistry, 1);
    reg->maps = g_ptr_array_new_with_free_func(map_info_free);
    for (int i = 0; i < ZM_KNOWN_MAP_COUNT; ++i) {
        const KnownMap *k = &ZM_KNOWN_MAPS[i];
        g_ptr_array_add(reg->maps,
                        map_info_new(k->id, k->title, k->description,
                                     k->zone_file, k->pack, k->dlc, TRUE));
    }
    return reg;
}

void zm_maps_free(ZmMapRegistry *reg)
{
    if (reg == NULL) {
        return;
    }
    g_ptr_array_free(reg->maps, TRUE);
    g_free(reg);
}

static gboolean file_has_zone_suffix(const char *name)
{
    return name != NULL && g_str_has_suffix(name, ".ff");
}

const ZmMapInfo *zm_maps_find(const ZmMapRegistry *reg, const char *id)
{
    if (reg == NULL || id == NULL) {
        return NULL;
    }
    for (guint i = 0; i < reg->maps->len; ++i) {
        const ZmMapInfo *m = g_ptr_array_index(reg->maps, i);
        if (g_ascii_strcasecmp(m->id, id) == 0) {
            return m;
        }
    }
    return NULL;
}

gboolean zm_maps_scan(ZmMapRegistry *reg, const char *game_dir)
{
    if (reg == NULL) {
        return FALSE;
    }
    for (guint i = 0; i < reg->maps->len; ++i) {
        ZmMapInfo *m = g_ptr_array_index(reg->maps, i);
        m->installed = FALSE;
    }
    if (game_dir == NULL || *game_dir == '\0') {
        return FALSE;
    }

    char *zone_dir = g_build_filename(game_dir, "zone", "Common", NULL);
    GError *error = NULL;
    GDir *dir = g_dir_open(zone_dir, 0, &error);
    if (dir == NULL) {
        /* A missing/inaccessible zone directory simply means no map is
         * installed; UI can show the game path as invalid. */
        if (error != NULL) {
            g_error_free(error);
        }
        g_free(zone_dir);
        return FALSE;
    }

    const char *entry = NULL;
    while ((entry = g_dir_read_name(dir)) != NULL) {
        if (!file_has_zone_suffix(entry)) {
            continue;
        }
        /* Patch overlays (<map>_patch.ff) are loaded automatically alongside
         * their base zone; they are not playable maps themselves. */
        if (g_str_has_suffix(entry, "_patch.ff")) {
            continue;
        }
        gboolean matched = FALSE;
        for (guint i = 0; i < reg->maps->len; ++i) {
            ZmMapInfo *m = g_ptr_array_index(reg->maps, i);
            if (g_ascii_strcasecmp(m->zone_file, entry) == 0) {
                m->installed = TRUE;
                matched = TRUE;
                break;
            }
        }
        if (matched) {
            continue;
        }

        /* Unknown *.ff files that look like Zombies maps are exposed as
         * detected entries, e.g. custom maps placed in zone/Common. */
        if (!g_str_has_prefix(entry, "zombie_") &&
            !g_str_has_prefix(entry, "zombietron")) {
            continue;
        }
        char *id = g_strndup(entry, strlen(entry) - 3);
        if (zm_maps_find(reg, id) == NULL) {
            char *title = prettify_map_id(id);
            ZmMapInfo *m = map_info_new(id, title,
                                        "Detected map file in zone/Common (DLC or custom).",
                                        entry, "Detected", TRUE, FALSE);
            m->installed = TRUE;
            g_ptr_array_add(reg->maps, m);
            g_free(title);
        }
        g_free(id);
    }
    g_dir_close(dir);
    g_free(zone_dir);
    return TRUE;
}

guint zm_maps_count(const ZmMapRegistry *reg)
{
    return reg != NULL && reg->maps != NULL ? reg->maps->len : 0;
}

const ZmMapInfo *zm_maps_at(const ZmMapRegistry *reg, guint index)
{
    if (reg == NULL || index >= reg->maps->len) {
        return NULL;
    }
    return g_ptr_array_index(reg->maps, index);
}

const ZmMapInfo *zm_maps_default(const ZmMapRegistry *reg)
{
    if (reg == NULL || reg->maps->len == 0) {
        return NULL;
    }
    const ZmMapInfo *def = zm_maps_find(reg, ZM_DEFAULT_MAP_ID);
    return def != NULL ? def : zm_maps_at(reg, 0);
}
