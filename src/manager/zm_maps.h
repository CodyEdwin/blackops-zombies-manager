/*
 * zm_maps.h - Registry of Zombies maps known to the manager.
 *
 * Base maps are always listed (with an "installed" flag based on the game's
 * zone files); known DLC maps are listed when their .ff file exists; any other
 * zombie_*.ff file found in zone/Common is added as a detected custom/DLC map.
 */
#ifndef ZM_MAPS_H
#define ZM_MAPS_H

#include <glib.h>

typedef struct ZmMapInfo {
    char    *id;           /* engine map id, e.g. "zombie_theater" */
    char    *title;        /* human title, e.g. "Kino der Toten" */
    char    *description;  /* one-line description shown on the card */
    char    *zone_file;    /* expected file name in zone/Common */
    char    *pack;         /* "Base", "DLC · Rezurrection", "Detected" */
    gboolean dlc;          /* TRUE for DLC / detected maps */
    gboolean installed;    /* zone file currently exists */
    gboolean builtin;      /* listed in the static known table */
} ZmMapInfo;

typedef struct ZmMapRegistry {
    GPtrArray *maps; /* ZmMapInfo* */
} ZmMapRegistry;

/* Create registry with the known base + DLC maps (installed=FALSE). */
ZmMapRegistry *zm_maps_new(void);
void           zm_maps_free(ZmMapRegistry *reg);

/* Scan <game_dir>/zone/Common for .ff files and update installed flags; adds unknown
 * zombie maps. Returns TRUE if the zone directory could be opened. */
gboolean zm_maps_scan(ZmMapRegistry *reg, const char *game_dir);

guint            zm_maps_count(const ZmMapRegistry *reg);
const ZmMapInfo *zm_maps_at(const ZmMapRegistry *reg, guint index);
const ZmMapInfo *zm_maps_find(const ZmMapRegistry *reg, const char *id);
/* Default map (zombie_theater) if present, otherwise first map, or NULL. */
const ZmMapInfo *zm_maps_default(const ZmMapRegistry *reg);

#endif /* ZM_MAPS_H */
