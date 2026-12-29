/*
 * zm_config.h - INI configuration shared by the manager and the overlay.
 *
 * The same file (~/.config/blackops-zombies-manager/config.ini) is read by the
 * GTK launcher and the injected DLL. The manager owns launch options and the
 * default reference; the overlay writes live hotkey changes back immediately.
 */
#ifndef ZM_CONFIG_H
#define ZM_CONFIG_H

#include <glib.h>
#include "zm_actions.h"

typedef struct ZmConfig {
    /* [general] */
    char    *game_dir;        /* absolute Linux path to game directory */
    char    *wine_prefix;     /* WINEPREFIX path */
    char    *wine_binary;     /* "wine" or absolute path */
    char    *last_map;        /* map id for quick launch / restore selection */
    gboolean inject_overlay;  /* launch injector after starting game */
    gboolean fullscreen;      /* pass +set r_fullscreen */
    gboolean enable_console;  /* enable developer console (monkeytoy=0) */
    char    *theme;           /* overlay accent preset: midnight/emerald/amber */

    /* [overlay] (edited in the in-game Settings tab, visible in manager) */
    double   overlay_scale;   /* 0.75 .. 1.75 */
    double   overlay_opacity; /* 0.50 .. 1.00 */
    gboolean show_fps;        /* overlay FPS counter */

    /* [aimbot] (edited in the in-game Aimbot tab; persisted so manager saves
     * never drop them). */
    gboolean aimbot_enabled;
    gboolean aimbot_ads_only;
    gboolean aimbot_headshot;
    double   aimbot_fov;          /* 2 .. 90 degrees half-angle */
    double   aimbot_max_distance; /* 50 .. 3000 world units */
    double   aimbot_smoothing;    /* 0.02 .. 1.00 (1 = snap) */
    int      aimbot_target_mode;  /* 0 crosshair, 1 nearest, 2 lowest HP */
    double   aimbot_lead_ms;      /* 0 .. 250 ms velocity lead */
    double   aimbot_jitter;       /* 0 .. 5 degrees humanisation */
    gboolean triggerbot_enabled;
    int      triggerbot_delay_ms; /* 0 .. 300 */
    int      triggerbot_chance;   /* 1 .. 100 percent */
    int      triggerbot_burst;    /* 1 .. 10 taps per burst */
    int      triggerbot_burst_gap_ms; /* 40 .. 500 ms between burst taps */

    /* [esp] (edited in the in-game ESP tab; persisted by the manager). */
    gboolean esp_enabled;
    gboolean esp_boxes;
    gboolean esp_health;
    gboolean esp_distance;
    gboolean esp_snaplines;
    double   esp_max_distance;    /* 100 .. 4000 world units */
    gboolean esp_health_bars;
    gboolean esp_names;
    gboolean esp_radar;
    gboolean esp_crosshair;
    gboolean esp_fov_circle;
    gboolean esp_fullbright;
    gboolean esp_nofog;

    /* [chams] model recolour via the D3D9 draw hook. */
    gboolean chams_enabled;
    int      chams_color;         /* palette index 0 .. 7 */
    gboolean chams_through_walls;

    /* [player] movement / weapon tunables. */
    double   player_speed_mult;      /* 1.0 .. 3.0 */
    gboolean player_no_fall_damage;
    gboolean player_infinite_sprint;
    double   player_melee_mult;      /* 1.0 .. 5.0 */
    gboolean player_no_recoil;
    gboolean player_no_sway;
    gboolean player_super_jump;      /* jump launch velocity impulse */
    double   player_jump_mult;       /* 1.0 .. 4.0 jump strength */
    double   player_melee_width_mult;/* 1.0 .. 5.0 melee width scale */
    double   player_sprint_speed_scale; /* 1.0 .. 3.0 (player_sprintSpeedScale) */
    double   player_back_speed_scale;   /* 0.5 .. 1.5 (player_backSpeedScale) */
    double   player_strafe_speed_scale; /* 0.5 .. 1.5 (player_strafeSpeedScale) */

    /* [camera] field of view + third-person camera (overlay dvars). */
    double   camera_fov;             /* 55 .. 120 degrees */
    gboolean camera_third_person;
    double   camera_third_person_range; /* 60 .. 300 units */

    /* [weapons] unlimited ammo hook + magazine size override. */
    gboolean unlimited_ammo;
    int      magazine_size;       /* 20 .. 999 rounds */
    gboolean shoot_through_walls; /* raise bullet penetration dvars */

    /* [zombies] multipliers (overlay per-frame). */
    double   zombie_health_multiplier; /* 1.0 .. 10.0 */
    double   zombie_damage_multiplier; /* 1.0 .. 100.0 */

    /* [guide] in-game instruction/test checklist panel (top-left overlay). */
    gboolean guide_enabled;
    char    *guide_title;         /* short heading */
    char    *guide_text;          /* steps separated by '|' */
    gboolean guide_status;        /* show live STATUS line in the panel */
    int      guide_autoshot_ms;   /* >0: auto screenshot+state every N ms */

    /* [hotkeys], one string per ZmActionId. Never NULL. */
    char    *hotkeys[ZM_ACTION_COUNT];
} ZmConfig;

/* Allocate a config populated with defaults. Free with zm_config_free(). */
ZmConfig *zm_config_new(void);
void      zm_config_free(ZmConfig *cfg);

/* Reset all fields (including hotkeys) to defaults. */
void zm_config_set_defaults(ZmConfig *cfg);

/* Parse INI text into cfg. Unknown keys/sections are ignored. Missing keys
 * keep their current/default values. Returns FALSE only for invalid args. */
gboolean zm_config_parse_string(ZmConfig *cfg, const char *text, GError **error);

/* Serialize the full config to newly allocated INI text. */
char *zm_config_to_string(const ZmConfig *cfg);

/* Load from path. A missing file is not an error: defaults stay in place.
 * Returns FALSE only if the file exists but cannot be read or parsed. */
gboolean zm_config_load(ZmConfig *cfg, const char *path, GError **error);

/* Write the config atomically-ish (g_file_set_contents creates parent dirs
 * via zm_paths_ensure_dir first). Returns FALSE and sets error on failure. */
gboolean zm_config_save(const ZmConfig *cfg, const char *path, GError **error);

/* Hotkey accessors. zm_config_set_hotkey duplicates key; an empty/NULL key
 * resets to the shared default for that action. */
const char *zm_config_get_hotkey(const ZmConfig *cfg, ZmActionId id);
void zm_config_set_hotkey(ZmConfig *cfg, ZmActionId id, const char *key);
void zm_config_reset_hotkeys(ZmConfig *cfg);

/* Parse a boolean-ish INI value ("1/0", "true/false", "yes/no", "on/off"). */
gboolean zm_config_parse_bool(const char *value, gboolean fallback);

#endif /* ZM_CONFIG_H */
