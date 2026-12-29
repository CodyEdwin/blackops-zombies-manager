/*
 * config.hpp - Shared INI configuration reader/writer for the overlay.
 *
 * The overlay reads launch/overlay settings and hotkeys from the same file as
 * the Linux manager. Writes are surgical (only the changed keys are replaced
 * inside their section), so manager-owned fields such as game_dir and
 * wine_prefix are never lost when the game updates a hotkey.
 */
#ifndef ZM_CONFIG_HPP
#define ZM_CONFIG_HPP

#include <string>
#include <utility>
#include <vector>

#include "zm_actions.h"

struct ZMConfig {
    std::string path;
    std::string hotkeys[ZM_ACTION_COUNT];
    double      overlay_scale = 1.0;
    double      overlay_opacity = 0.82;
    bool        show_fps = false;
    std::string theme = "reddot";
    bool        console_enabled = true;

    /* [guide] in-game instruction checklist panel (read only for the overlay). */
    bool        guide_enabled = false;
    std::string guide_title;
    std::string guide_text; /* steps separated by '|' */
    bool        guide_status = false;   /* show live STATUS line in the panel */
    int         guide_autoshot_ms = 0;  /* >0: auto screenshot+state every N ms */

    /* [aimbot] (edited in the in-game Aimbot tab, persisted by the overlay). */
    bool        aimbot_enabled = false;
    bool        aimbot_ads_only = true;  /* only track while aiming down sights */
    bool        aimbot_head = true;      /* true = head, false = chest */
    double      aimbot_fov = 20.0;       /* half-angle cone around the crosshair */
    double      aimbot_max_distance = 800.0;
    double      aimbot_smoothing = 0.35; /* 1.0 = snap, lower = smoother */
    int         aimbot_target_mode = 0;  /* 0 crosshair, 1 nearest, 2 lowest HP */
    double      aimbot_lead_ms = 0.0;    /* 0..250 ms velocity lead */
    double      aimbot_jitter = 0.0;     /* 0..5 deg humanisation wobble */
    bool        triggerbot_enabled = false;
    int         triggerbot_delay_ms = 60; /* 0..300 ms on-target delay */
    int         triggerbot_chance = 100;  /* 1..100 percent per burst */
    int         triggerbot_burst = 1;     /* 1..10 taps per burst */
    int         triggerbot_burst_gap_ms = 90; /* 40..500 ms between burst taps */

    /* [esp] (edited in the in-game ESP tab, persisted by the overlay). */
    bool        esp_enabled = false;
    bool        esp_boxes = true;
    bool        esp_health = true;
    bool        esp_distance = true;
    bool        esp_snaplines = false;
    double      esp_max_distance = 1500.0;
    bool        esp_health_bars = true;
    bool        esp_names = true;
    bool        esp_radar = false;
    bool        esp_crosshair = false;
    bool        esp_fov_circle = true;
    bool        esp_fullbright = false;
    bool        esp_nofog = false;

    /* [chams] model recolour via the D3D9 DrawIndexedPrimitive hook. */
    bool        chams_enabled = false;
    int         chams_color = 0;          /* palette index 0..7 */
    bool        chams_through_walls = true;

    /* [player] movement / weapon tunables. */
    double      player_speed_mult = 1.0;    /* 1.0 .. 3.0 (g_speed multiplier) */
    bool        player_no_fall_damage = false;
    bool        player_infinite_sprint = false;
    double      player_melee_mult = 1.0;    /* 1.0 .. 5.0 (melee range scale) */
    bool        player_no_recoil = false;
    bool        player_no_sway = false;
    bool        player_super_jump = false;  /* jump launch velocity impulse */
    double      player_jump_mult = 2.0;     /* 1.0 .. 4.0 jump strength */
    double      player_melee_width_mult = 1.0; /* 1.0 .. 5.0 melee width scale */
    double      player_sprint_speed_scale = 1.5; /* 1.0 .. 3.0 (base 1.5) */
    double      player_back_speed_scale = 0.7;   /* 0.5 .. 1.5 (base 0.7) */
    double      player_strafe_speed_scale = 0.8; /* 0.5 .. 1.5 (base 0.8) */

    /* [camera] field of view + third-person camera (dvars). */
    double      camera_fov = 65.0;                 /* 55 .. 120 degrees */
    bool        camera_third_person = false;
    double      camera_third_person_range = 120.0; /* 60 .. 300 units */

    /* [weapons] unlimited ammo hook + magazine size override (Collection
     * Edition ammo clamp hook). */
    bool        unlimited_ammo = false;
    int         magazine_size = 420; /* rounds written after each shot; 20..999 */
    bool        shoot_through_walls = false; /* raise penetration dvars */

    /* [zombies] health / damage multipliers (per-frame, persisted). */
    double      zombie_health_multiplier = 1.0; /* 1.0 .. 10.0 */
    double      zombie_damage_multiplier = 1.0; /* 1.0 .. 100.0 (player weapon damage) */

    void set_defaults();
};

/* Resolve config.ini from ZOMBIES_MANAGER_CONFIG, else %APPDATA%. */
std::string config_default_path();

/* Load values from cfg.path (defaults remain for missing keys). */
bool config_load(ZMConfig &cfg);

/* Persist only the [hotkeys] section or the overlay/theme keys. */
bool config_save_hotkeys(const ZMConfig &cfg);
bool config_save_overlay(const ZMConfig &cfg);
/* Persist [aimbot] and [esp] settings (surgical update, other keys kept). */
bool config_save_vision(const ZMConfig &cfg);
/* Persist [weapons] (unlimited ammo / magazine size). */
bool config_save_weapons(const ZMConfig &cfg);
/* Persist [zombies] (health / damage multipliers). */
bool config_save_zombies(const ZMConfig &cfg);
/* Persist [player] (movement / weapon tunables). */
bool config_save_player(const ZMConfig &cfg);
/* Persist [camera] (FOV + third-person camera). */
bool config_save_camera(const ZMConfig &cfg);
/* Persist [chams] (model recolour settings). */
bool config_save_chams(const ZMConfig &cfg);

/* Utility exposed for tests and callers: trim ASCII whitespace. */
std::string zm_trim(const std::string &text);

#endif /* ZM_CONFIG_HPP */
