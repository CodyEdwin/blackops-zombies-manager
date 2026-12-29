/*
 * zm_config.c - INI configuration shared by the manager and the overlay.
 */
#include "zm_config.h"
#include "zm_paths.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------------- */
/* Small string helpers                                                      */
/* ------------------------------------------------------------------------- */

static char *trim_in_place(char *s)
{
    if (s == NULL) {
        return NULL;
    }
    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') {
        ++s;
    }
    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == ' ' || s[len - 1] == '\t' ||
                       s[len - 1] == '\r' || s[len - 1] == '\n')) {
        s[--len] = '\0';
    }
    return s;
}

/* Strip one pair of surrounding quotes if present (INI files often quote
 * paths). Unquoted values are returned unchanged. */
static void unquote_in_place(char *s)
{
    size_t len = strlen(s);
    if (len >= 2 &&
        ((s[0] == '"' && s[len - 1] == '"') ||
         (s[0] == '\'' && s[len - 1] == '\''))) {
        memmove(s, s + 1, len - 2);
        s[len - 2] = '\0';
    }
}

static void replace_string(char **dst, const char *src)
{
    g_free(*dst);
    *dst = g_strdup(src != NULL ? src : "");
}

/* ------------------------------------------------------------------------- */
/* Public lifecycle                                                          */
/* ------------------------------------------------------------------------- */

void zm_config_set_defaults(ZmConfig *cfg)
{
    if (cfg == NULL) {
        return;
    }

    replace_string(&cfg->game_dir, "");
    g_free(cfg->game_dir);
    cfg->game_dir = zm_paths_default_game_dir();

    replace_string(&cfg->wine_prefix, "");
    g_free(cfg->wine_prefix);
    cfg->wine_prefix = zm_paths_default_wine_prefix();

    replace_string(&cfg->wine_binary, ZM_DEFAULT_WINE_BINARY);
    replace_string(&cfg->last_map, ZM_DEFAULT_MAP_ID);
    replace_string(&cfg->theme, "reddot");
    cfg->guide_enabled = FALSE;
    replace_string(&cfg->guide_title, "");
    replace_string(&cfg->guide_text, "");
    cfg->guide_status = FALSE;
    cfg->guide_autoshot_ms = 0;

    cfg->inject_overlay = TRUE;
    cfg->fullscreen = TRUE;
    cfg->enable_console = TRUE;

    cfg->overlay_scale = 1.0;
    cfg->overlay_opacity = 0.82;
    cfg->show_fps = FALSE;

    cfg->aimbot_enabled = FALSE;
    cfg->aimbot_ads_only = TRUE;
    cfg->aimbot_headshot = TRUE;
    cfg->aimbot_fov = 20.0;
    cfg->aimbot_max_distance = 800.0;
    cfg->aimbot_smoothing = 0.35;
    cfg->aimbot_target_mode = 0;
    cfg->aimbot_lead_ms = 0.0;
    cfg->aimbot_jitter = 0.0;
    cfg->triggerbot_enabled = FALSE;
    cfg->triggerbot_delay_ms = 60;
    cfg->triggerbot_chance = 100;
    cfg->triggerbot_burst = 1;
    cfg->triggerbot_burst_gap_ms = 90;

    cfg->esp_enabled = FALSE;
    cfg->esp_boxes = TRUE;
    cfg->esp_health = TRUE;
    cfg->esp_distance = TRUE;
    cfg->esp_snaplines = FALSE;
    cfg->esp_max_distance = 1500.0;
    cfg->esp_health_bars = TRUE;
    cfg->esp_names = TRUE;
    cfg->esp_radar = FALSE;
    cfg->esp_crosshair = FALSE;
    cfg->esp_fov_circle = TRUE;
    cfg->esp_fullbright = FALSE;
    cfg->esp_nofog = FALSE;
    cfg->chams_enabled = FALSE;
    cfg->chams_color = 0;
    cfg->chams_through_walls = TRUE;

    cfg->player_speed_mult = 1.0;
    cfg->player_no_fall_damage = FALSE;
    cfg->player_infinite_sprint = FALSE;
    cfg->player_melee_mult = 1.0;
    cfg->player_no_recoil = FALSE;
    cfg->player_no_sway = FALSE;
    cfg->player_super_jump = FALSE;
    cfg->player_jump_mult = 2.0;
    cfg->player_melee_width_mult = 1.0;
    cfg->player_sprint_speed_scale = 1.5;
    cfg->player_back_speed_scale = 0.7;
    cfg->player_strafe_speed_scale = 0.8;

    cfg->camera_fov = 65.0;
    cfg->camera_third_person = FALSE;
    cfg->camera_third_person_range = 120.0;

    cfg->unlimited_ammo = FALSE;
    cfg->magazine_size = 420;
    cfg->shoot_through_walls = FALSE;

    cfg->zombie_health_multiplier = 1.0;
    cfg->zombie_damage_multiplier = 1.0;

    for (int i = 0; i < ZM_ACTION_COUNT; ++i) {
        const char *def = zm_hotkey_default_key((ZmActionId)i);
        replace_string(&cfg->hotkeys[i], def);
    }
}

ZmConfig *zm_config_new(void)
{
    ZmConfig *cfg = g_new0(ZmConfig, 1);
    zm_config_set_defaults(cfg);
    return cfg;
}

void zm_config_free(ZmConfig *cfg)
{
    if (cfg == NULL) {
        return;
    }
    g_free(cfg->game_dir);
    g_free(cfg->wine_prefix);
    g_free(cfg->wine_binary);
    g_free(cfg->last_map);
    g_free(cfg->theme);
    g_free(cfg->guide_title);
    g_free(cfg->guide_text);
    for (int i = 0; i < ZM_ACTION_COUNT; ++i) {
        g_free(cfg->hotkeys[i]);
    }
    g_free(cfg);
}

/* ------------------------------------------------------------------------- */
/* Parsing                                                                   */
/* ------------------------------------------------------------------------- */

gboolean zm_config_parse_bool(const char *value, gboolean fallback)
{
    if (value == NULL || *value == '\0') {
        return fallback;
    }
    if (g_ascii_strcasecmp(value, "1") == 0 ||
        g_ascii_strcasecmp(value, "true") == 0 ||
        g_ascii_strcasecmp(value, "yes") == 0 ||
        g_ascii_strcasecmp(value, "on") == 0) {
        return TRUE;
    }
    if (g_ascii_strcasecmp(value, "0") == 0 ||
        g_ascii_strcasecmp(value, "false") == 0 ||
        g_ascii_strcasecmp(value, "no") == 0 ||
        g_ascii_strcasecmp(value, "off") == 0) {
        return FALSE;
    }
    return fallback;
}

static double parse_double_fallback(const char *value, double fallback)
{
    if (value == NULL || *value == '\0') {
        return fallback;
    }
    char *end = NULL;
    errno = 0;
    double v = g_ascii_strtod(value, &end);
    if (errno != 0 || end == value) {
        return fallback;
    }
    return v;
}

static void apply_hotkey(ZmConfig *cfg, const char *key, const char *value)
{
    /* v0.1.0 shipped toggle_menu=Insert. Treat that legacy default as "+" so
     * existing config files pick up the v0.1.1+ toggle key automatically. */
    if (g_strcmp0(key, "toggle_menu") == 0 && g_strcmp0(value, "Insert") == 0) {
        value = "+";
    }
    for (int i = 0; i < ZM_ACTION_COUNT; ++i) {
        if (g_strcmp0(ZM_HOTKEY_DEFAULTS[i].config_key, key) == 0) {
            zm_config_set_hotkey(cfg, ZM_HOTKEY_DEFAULTS[i].id, value);
            return;
        }
    }
}

static void apply_general(ZmConfig *cfg, const char *key, const char *value)
{
    if (strcmp(key, "game_dir") == 0) {
        char *expanded = zm_paths_expand(value);
        g_free(cfg->game_dir);
        cfg->game_dir = expanded;
    } else if (strcmp(key, "wine_prefix") == 0) {
        char *expanded = zm_paths_expand(value);
        g_free(cfg->wine_prefix);
        cfg->wine_prefix = expanded;
    } else if (strcmp(key, "wine_binary") == 0) {
        replace_string(&cfg->wine_binary, value);
    } else if (strcmp(key, "last_map") == 0) {
        replace_string(&cfg->last_map, value);
    } else if (strcmp(key, "inject_overlay") == 0) {
        cfg->inject_overlay = zm_config_parse_bool(value, cfg->inject_overlay);
    } else if (strcmp(key, "fullscreen") == 0) {
        cfg->fullscreen = zm_config_parse_bool(value, cfg->fullscreen);
    } else if (strcmp(key, "enable_console") == 0) {
        cfg->enable_console = zm_config_parse_bool(value, cfg->enable_console);
    } else if (strcmp(key, "theme") == 0) {
        replace_string(&cfg->theme, value);
    } else if (strcmp(key, "guide_enabled") == 0) {
        cfg->guide_enabled = zm_config_parse_bool(value, cfg->guide_enabled);
    } else if (strcmp(key, "guide_title") == 0) {
        replace_string(&cfg->guide_title, value);
    } else if (strcmp(key, "guide_text") == 0) {
        replace_string(&cfg->guide_text, value);
    } else if (strcmp(key, "guide_status") == 0) {
        cfg->guide_status = zm_config_parse_bool(value, cfg->guide_status);
    } else if (strcmp(key, "guide_autoshot_ms") == 0) {
        double v = parse_double_fallback(value, cfg->guide_autoshot_ms);
        int iv = (int)(v + 0.5);
        if (iv < 0) iv = 0;
        if (iv > 10000) iv = 10000;
        cfg->guide_autoshot_ms = iv;
    } else if (strcmp(key, "overlay_scale") == 0) {
        double v = parse_double_fallback(value, cfg->overlay_scale);
        cfg->overlay_scale = CLAMP(v, 0.75, 1.75);
    } else if (strcmp(key, "overlay_opacity") == 0) {
        double v = parse_double_fallback(value, cfg->overlay_opacity);
        cfg->overlay_opacity = CLAMP(v, 0.50, 1.00);
    } else if (strcmp(key, "show_fps") == 0) {
        cfg->show_fps = zm_config_parse_bool(value, cfg->show_fps);
    } else if (strcmp(key, "aimbot_enabled") == 0) {
        cfg->aimbot_enabled = zm_config_parse_bool(value, cfg->aimbot_enabled);
    } else if (strcmp(key, "aimbot_ads_only") == 0) {
        cfg->aimbot_ads_only = zm_config_parse_bool(value, cfg->aimbot_ads_only);
    } else if (strcmp(key, "aimbot_headshot") == 0) {
        cfg->aimbot_headshot = zm_config_parse_bool(value, cfg->aimbot_headshot);
    } else if (strcmp(key, "aimbot_fov") == 0) {
        double v = parse_double_fallback(value, cfg->aimbot_fov);
        cfg->aimbot_fov = CLAMP(v, 2.0, 90.0);
    } else if (strcmp(key, "aimbot_max_distance") == 0) {
        double v = parse_double_fallback(value, cfg->aimbot_max_distance);
        cfg->aimbot_max_distance = CLAMP(v, 50.0, 3000.0);
    } else if (strcmp(key, "aimbot_smoothing") == 0) {
        double v = parse_double_fallback(value, cfg->aimbot_smoothing);
        cfg->aimbot_smoothing = CLAMP(v, 0.02, 1.0);
    } else if (strcmp(key, "aimbot_target_mode") == 0) {
        double v = parse_double_fallback(value, cfg->aimbot_target_mode);
        int iv = (int)(v + 0.5);
        if (iv < 0) iv = 0;
        if (iv > 2) iv = 2;
        cfg->aimbot_target_mode = iv;
    } else if (strcmp(key, "aimbot_lead_ms") == 0) {
        double v = parse_double_fallback(value, cfg->aimbot_lead_ms);
        cfg->aimbot_lead_ms = CLAMP(v, 0.0, 250.0);
    } else if (strcmp(key, "aimbot_jitter") == 0) {
        double v = parse_double_fallback(value, cfg->aimbot_jitter);
        cfg->aimbot_jitter = CLAMP(v, 0.0, 5.0);
    } else if (strcmp(key, "triggerbot_enabled") == 0) {
        cfg->triggerbot_enabled = zm_config_parse_bool(value, cfg->triggerbot_enabled);
    } else if (strcmp(key, "triggerbot_delay_ms") == 0) {
        double v = parse_double_fallback(value, cfg->triggerbot_delay_ms);
        int iv = (int)(v + 0.5);
        if (iv < 0) iv = 0;
        if (iv > 300) iv = 300;
        cfg->triggerbot_delay_ms = iv;
    } else if (strcmp(key, "triggerbot_chance") == 0) {
        double v = parse_double_fallback(value, cfg->triggerbot_chance);
        int iv = (int)(v + 0.5);
        if (iv < 1) iv = 1;
        if (iv > 100) iv = 100;
        cfg->triggerbot_chance = iv;
    } else if (strcmp(key, "triggerbot_burst") == 0) {
        double v = parse_double_fallback(value, cfg->triggerbot_burst);
        int iv = (int)(v + 0.5);
        if (iv < 1) iv = 1;
        if (iv > 10) iv = 10;
        cfg->triggerbot_burst = iv;
    } else if (strcmp(key, "triggerbot_burst_gap_ms") == 0) {
        double v = parse_double_fallback(value, cfg->triggerbot_burst_gap_ms);
        int iv = (int)(v + 0.5);
        if (iv < 40) iv = 40;
        if (iv > 500) iv = 500;
        cfg->triggerbot_burst_gap_ms = iv;
    } else if (strcmp(key, "esp_enabled") == 0) {
        cfg->esp_enabled = zm_config_parse_bool(value, cfg->esp_enabled);
    } else if (strcmp(key, "esp_boxes") == 0) {
        cfg->esp_boxes = zm_config_parse_bool(value, cfg->esp_boxes);
    } else if (strcmp(key, "esp_health") == 0) {
        cfg->esp_health = zm_config_parse_bool(value, cfg->esp_health);
    } else if (strcmp(key, "esp_distance") == 0) {
        cfg->esp_distance = zm_config_parse_bool(value, cfg->esp_distance);
    } else if (strcmp(key, "esp_snaplines") == 0) {
        cfg->esp_snaplines = zm_config_parse_bool(value, cfg->esp_snaplines);
    } else if (strcmp(key, "esp_max_distance") == 0) {
        double v = parse_double_fallback(value, cfg->esp_max_distance);
        cfg->esp_max_distance = CLAMP(v, 100.0, 4000.0);
    } else if (strcmp(key, "esp_health_bars") == 0) {
        cfg->esp_health_bars = zm_config_parse_bool(value, cfg->esp_health_bars);
    } else if (strcmp(key, "esp_names") == 0) {
        cfg->esp_names = zm_config_parse_bool(value, cfg->esp_names);
    } else if (strcmp(key, "esp_radar") == 0) {
        cfg->esp_radar = zm_config_parse_bool(value, cfg->esp_radar);
    } else if (strcmp(key, "esp_crosshair") == 0) {
        cfg->esp_crosshair = zm_config_parse_bool(value, cfg->esp_crosshair);
    } else if (strcmp(key, "esp_fov_circle") == 0) {
        cfg->esp_fov_circle = zm_config_parse_bool(value, cfg->esp_fov_circle);
    } else if (strcmp(key, "esp_fullbright") == 0) {
        cfg->esp_fullbright = zm_config_parse_bool(value, cfg->esp_fullbright);
    } else if (strcmp(key, "esp_nofog") == 0) {
        cfg->esp_nofog = zm_config_parse_bool(value, cfg->esp_nofog);
    } else if (strcmp(key, "chams_enabled") == 0) {
        cfg->chams_enabled = zm_config_parse_bool(value, cfg->chams_enabled);
    } else if (strcmp(key, "chams_color") == 0) {
        double v = parse_double_fallback(value, cfg->chams_color);
        int iv = (int)(v + 0.5);
        if (iv < 0) iv = 0;
        if (iv > 7) iv = 7;
        cfg->chams_color = iv;
    } else if (strcmp(key, "chams_through_walls") == 0) {
        cfg->chams_through_walls = zm_config_parse_bool(value, cfg->chams_through_walls);
    } else if (strcmp(key, "player_speed_mult") == 0) {
        double v = parse_double_fallback(value, cfg->player_speed_mult);
        cfg->player_speed_mult = CLAMP(v, 1.0, 3.0);
    } else if (strcmp(key, "player_no_fall_damage") == 0) {
        cfg->player_no_fall_damage = zm_config_parse_bool(value, cfg->player_no_fall_damage);
    } else if (strcmp(key, "player_infinite_sprint") == 0) {
        cfg->player_infinite_sprint = zm_config_parse_bool(value, cfg->player_infinite_sprint);
    } else if (strcmp(key, "player_melee_mult") == 0) {
        double v = parse_double_fallback(value, cfg->player_melee_mult);
        cfg->player_melee_mult = CLAMP(v, 1.0, 5.0);
    } else if (strcmp(key, "player_no_recoil") == 0) {
        cfg->player_no_recoil = zm_config_parse_bool(value, cfg->player_no_recoil);
    } else if (strcmp(key, "player_no_sway") == 0) {
        cfg->player_no_sway = zm_config_parse_bool(value, cfg->player_no_sway);
    } else if (strcmp(key, "player_super_jump") == 0) {
        cfg->player_super_jump = zm_config_parse_bool(value, cfg->player_super_jump);
    } else if (strcmp(key, "player_jump_mult") == 0) {
        double v = parse_double_fallback(value, cfg->player_jump_mult);
        cfg->player_jump_mult = CLAMP(v, 1.0, 4.0);
    } else if (strcmp(key, "player_melee_width_mult") == 0) {
        double v = parse_double_fallback(value, cfg->player_melee_width_mult);
        cfg->player_melee_width_mult = CLAMP(v, 1.0, 5.0);
    } else if (strcmp(key, "player_sprint_speed_scale") == 0) {
        double v = parse_double_fallback(value, cfg->player_sprint_speed_scale);
        cfg->player_sprint_speed_scale = CLAMP(v, 1.0, 3.0);
    } else if (strcmp(key, "player_back_speed_scale") == 0) {
        double v = parse_double_fallback(value, cfg->player_back_speed_scale);
        cfg->player_back_speed_scale = CLAMP(v, 0.5, 1.5);
    } else if (strcmp(key, "player_strafe_speed_scale") == 0) {
        double v = parse_double_fallback(value, cfg->player_strafe_speed_scale);
        cfg->player_strafe_speed_scale = CLAMP(v, 0.5, 1.5);
    } else if (strcmp(key, "camera_fov") == 0) {
        double v = parse_double_fallback(value, cfg->camera_fov);
        cfg->camera_fov = CLAMP(v, 55.0, 120.0);
    } else if (strcmp(key, "camera_third_person") == 0) {
        cfg->camera_third_person = zm_config_parse_bool(value, cfg->camera_third_person);
    } else if (strcmp(key, "camera_third_person_range") == 0) {
        double v = parse_double_fallback(value, cfg->camera_third_person_range);
        cfg->camera_third_person_range = CLAMP(v, 60.0, 300.0);
    } else if (strcmp(key, "unlimited_ammo") == 0) {
        cfg->unlimited_ammo = zm_config_parse_bool(value, cfg->unlimited_ammo);
    } else if (strcmp(key, "magazine_size") == 0) {
        double v = parse_double_fallback(value, cfg->magazine_size);
        int iv = (int)(v + 0.5);
        if (iv < 20) iv = 20;
        if (iv > 999) iv = 999;
        cfg->magazine_size = iv;
    } else if (strcmp(key, "shoot_through_walls") == 0) {
        cfg->shoot_through_walls = zm_config_parse_bool(value, cfg->shoot_through_walls);
    } else if (strcmp(key, "zombie_health_multiplier") == 0) {
        double v = parse_double_fallback(value, cfg->zombie_health_multiplier);
        cfg->zombie_health_multiplier = CLAMP(v, 1.0, 10.0);
    } else if (strcmp(key, "zombie_damage_multiplier") == 0) {
        double v = parse_double_fallback(value, cfg->zombie_damage_multiplier);
        cfg->zombie_damage_multiplier = CLAMP(v, 1.0, 100.0);
    }
    /* Unknown keys are deliberately ignored for forwards compatibility. */
}

gboolean zm_config_parse_string(ZmConfig *cfg, const char *text, GError **error)
{
    if (cfg == NULL || text == NULL) {
        g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
                    "Invalid arguments to config parser");
        return FALSE;
    }

    char section[64] = "general";
    char *copy = g_strdup(text);
    char **lines = g_strsplit(copy, "\n", -1);
    for (int i = 0; lines != NULL && lines[i] != NULL; ++i) {
        char *line = trim_in_place(lines[i]);
        if (*line == '\0' || *line == '#' || *line == ';') {
            continue;
        }
        if (*line == '[') {
            char *close = strchr(line, ']');
            if (close != NULL) {
                *close = '\0';
                g_strlcpy(section, trim_in_place(line + 1), sizeof(section));
            }
            continue;
        }
        char *eq = strchr(line, '=');
        if (eq == NULL) {
            continue;
        }
        *eq = '\0';
        char *key = trim_in_place(line);
        char *value = trim_in_place(eq + 1);
        unquote_in_place(value);
        if (*key == '\0') {
            continue;
        }
        if (g_ascii_strcasecmp(section, "hotkeys") == 0) {
            apply_hotkey(cfg, key, value);
        } else if (g_ascii_strcasecmp(section, "general") == 0) {
            apply_general(cfg, key, value);
        } else if (g_ascii_strcasecmp(section, "overlay") == 0) {
            apply_general(cfg, key, value);
        } else if (g_ascii_strcasecmp(section, "aimbot") == 0 ||
                   g_ascii_strcasecmp(section, "esp") == 0 ||
                   g_ascii_strcasecmp(section, "weapons") == 0 ||
                   g_ascii_strcasecmp(section, "zombies") == 0 ||
                   g_ascii_strcasecmp(section, "player") == 0 ||
                   g_ascii_strcasecmp(section, "camera") == 0 ||
                   g_ascii_strcasecmp(section, "chams") == 0 ||
                   g_ascii_strcasecmp(section, "guide") == 0) {
            /* Aimbot/ESP/weapons/zombies keys are prefixed and share the
             * generic key/value handler with the other overlay settings. */
            apply_general(cfg, key, value);
        }
    }
    g_strfreev(lines);
    g_free(copy);
    return TRUE;
}

/* ------------------------------------------------------------------------- */
/* Serialization                                                             */
/* ------------------------------------------------------------------------- */

char *zm_config_to_string(const ZmConfig *cfg)
{
    if (cfg == NULL) {
        return g_strdup("");
    }
    GString *s = g_string_new(NULL);
    g_string_append(s, "; Black Ops Zombies Manager configuration\n");
    g_string_append_printf(s, "; format version %d - safe to edit while game is closed\n\n",
                           ZM_CONFIG_VERSION);
    g_string_append(s, "[general]\n");
    g_string_append_printf(s, "game_dir=%s\n", cfg->game_dir != NULL ? cfg->game_dir : "");
    g_string_append_printf(s, "wine_prefix=%s\n", cfg->wine_prefix != NULL ? cfg->wine_prefix : "");
    g_string_append_printf(s, "wine_binary=%s\n", cfg->wine_binary != NULL ? cfg->wine_binary : "");
    g_string_append_printf(s, "last_map=%s\n", cfg->last_map != NULL ? cfg->last_map : ZM_DEFAULT_MAP_ID);
    g_string_append_printf(s, "inject_overlay=%d\n", cfg->inject_overlay ? 1 : 0);
    g_string_append_printf(s, "fullscreen=%d\n", cfg->fullscreen ? 1 : 0);
    g_string_append_printf(s, "enable_console=%d\n", cfg->enable_console ? 1 : 0);
    g_string_append_printf(s, "theme=%s\n\n", cfg->theme != NULL ? cfg->theme : "midnight");

    g_string_append(s, "[overlay]\n");
    g_string_append_printf(s, "overlay_scale=%.2f\n", cfg->overlay_scale);
    g_string_append_printf(s, "overlay_opacity=%.2f\n", cfg->overlay_opacity);
    g_string_append_printf(s, "show_fps=%d\n\n", cfg->show_fps ? 1 : 0);

    g_string_append(s, "[aimbot]\n");
    g_string_append_printf(s, "aimbot_enabled=%d\n", cfg->aimbot_enabled ? 1 : 0);
    g_string_append_printf(s, "aimbot_ads_only=%d\n", cfg->aimbot_ads_only ? 1 : 0);
    g_string_append_printf(s, "aimbot_headshot=%d\n", cfg->aimbot_headshot ? 1 : 0);
    g_string_append_printf(s, "aimbot_fov=%.1f\n", cfg->aimbot_fov);
    g_string_append_printf(s, "aimbot_max_distance=%.0f\n", cfg->aimbot_max_distance);
    g_string_append_printf(s, "aimbot_smoothing=%.2f\n", cfg->aimbot_smoothing);
    g_string_append_printf(s, "aimbot_target_mode=%d\n", cfg->aimbot_target_mode);
    g_string_append_printf(s, "aimbot_lead_ms=%.0f\n", cfg->aimbot_lead_ms);
    g_string_append_printf(s, "aimbot_jitter=%.2f\n", cfg->aimbot_jitter);
    g_string_append_printf(s, "triggerbot_enabled=%d\n", cfg->triggerbot_enabled ? 1 : 0);
    g_string_append_printf(s, "triggerbot_delay_ms=%d\n", cfg->triggerbot_delay_ms);
    g_string_append_printf(s, "triggerbot_chance=%d\n", cfg->triggerbot_chance);
    g_string_append_printf(s, "triggerbot_burst=%d\n", cfg->triggerbot_burst);
    g_string_append_printf(s, "triggerbot_burst_gap_ms=%d\n\n",
                           cfg->triggerbot_burst_gap_ms);

    g_string_append(s, "[esp]\n");
    g_string_append_printf(s, "esp_enabled=%d\n", cfg->esp_enabled ? 1 : 0);
    g_string_append_printf(s, "esp_boxes=%d\n", cfg->esp_boxes ? 1 : 0);
    g_string_append_printf(s, "esp_health=%d\n", cfg->esp_health ? 1 : 0);
    g_string_append_printf(s, "esp_distance=%d\n", cfg->esp_distance ? 1 : 0);
    g_string_append_printf(s, "esp_snaplines=%d\n", cfg->esp_snaplines ? 1 : 0);
    g_string_append_printf(s, "esp_max_distance=%.0f\n", cfg->esp_max_distance);
    g_string_append_printf(s, "esp_health_bars=%d\n", cfg->esp_health_bars ? 1 : 0);
    g_string_append_printf(s, "esp_names=%d\n", cfg->esp_names ? 1 : 0);
    g_string_append_printf(s, "esp_radar=%d\n", cfg->esp_radar ? 1 : 0);
    g_string_append_printf(s, "esp_crosshair=%d\n", cfg->esp_crosshair ? 1 : 0);
    g_string_append_printf(s, "esp_fov_circle=%d\n", cfg->esp_fov_circle ? 1 : 0);
    g_string_append_printf(s, "esp_fullbright=%d\n", cfg->esp_fullbright ? 1 : 0);
    g_string_append_printf(s, "esp_nofog=%d\n\n", cfg->esp_nofog ? 1 : 0);

    g_string_append(s, "[chams]\n");
    g_string_append_printf(s, "chams_enabled=%d\n", cfg->chams_enabled ? 1 : 0);
    g_string_append_printf(s, "chams_color=%d\n", cfg->chams_color);
    g_string_append_printf(s, "chams_through_walls=%d\n\n", cfg->chams_through_walls ? 1 : 0);

    g_string_append(s, "[guide]\n");
    g_string_append_printf(s, "guide_enabled=%d\n", cfg->guide_enabled ? 1 : 0);
    g_string_append_printf(s, "guide_title=%s\n",
                           cfg->guide_title != NULL ? cfg->guide_title : "");
    g_string_append_printf(s, "guide_text=%s\n",
                           cfg->guide_text != NULL ? cfg->guide_text : "");
    g_string_append_printf(s, "guide_status=%d\n", cfg->guide_status ? 1 : 0);
    g_string_append_printf(s, "guide_autoshot_ms=%d\n\n", cfg->guide_autoshot_ms);

    g_string_append(s, "[player]\n");
    g_string_append_printf(s, "player_speed_mult=%.2f\n", cfg->player_speed_mult);
    g_string_append_printf(s, "player_no_fall_damage=%d\n", cfg->player_no_fall_damage ? 1 : 0);
    g_string_append_printf(s, "player_infinite_sprint=%d\n", cfg->player_infinite_sprint ? 1 : 0);
    g_string_append_printf(s, "player_melee_mult=%.2f\n", cfg->player_melee_mult);
    g_string_append_printf(s, "player_no_recoil=%d\n", cfg->player_no_recoil ? 1 : 0);
    g_string_append_printf(s, "player_no_sway=%d\n", cfg->player_no_sway ? 1 : 0);
    g_string_append_printf(s, "player_super_jump=%d\n", cfg->player_super_jump ? 1 : 0);
    g_string_append_printf(s, "player_jump_mult=%.2f\n", cfg->player_jump_mult);
    g_string_append_printf(s, "player_melee_width_mult=%.2f\n", cfg->player_melee_width_mult);
    g_string_append_printf(s, "player_sprint_speed_scale=%.2f\n", cfg->player_sprint_speed_scale);
    g_string_append_printf(s, "player_back_speed_scale=%.2f\n", cfg->player_back_speed_scale);
    g_string_append_printf(s, "player_strafe_speed_scale=%.2f\n\n",
                           cfg->player_strafe_speed_scale);

    g_string_append(s, "[camera]\n");
    g_string_append_printf(s, "camera_fov=%.1f\n", cfg->camera_fov);
    g_string_append_printf(s, "camera_third_person=%d\n", cfg->camera_third_person ? 1 : 0);
    g_string_append_printf(s, "camera_third_person_range=%.0f\n\n",
                           cfg->camera_third_person_range);

    g_string_append(s, "[weapons]\n");
    g_string_append_printf(s, "unlimited_ammo=%d\n", cfg->unlimited_ammo ? 1 : 0);
    g_string_append_printf(s, "magazine_size=%d\n", cfg->magazine_size);
    g_string_append_printf(s, "shoot_through_walls=%d\n\n", cfg->shoot_through_walls ? 1 : 0);

    g_string_append(s, "[zombies]\n");
    g_string_append_printf(s, "zombie_health_multiplier=%.2f\n", cfg->zombie_health_multiplier);
    g_string_append_printf(s, "zombie_damage_multiplier=%.2f\n\n", cfg->zombie_damage_multiplier);

    g_string_append(s, "[hotkeys]\n");
    for (int i = 0; i < ZM_ACTION_COUNT; ++i) {
        const char *key = zm_hotkey_config_key((ZmActionId)i);
        const char *val = cfg->hotkeys[i] != NULL ? cfg->hotkeys[i] : "";
        g_string_append_printf(s, "%s=%s\n", key, val);
    }
    return g_string_free(s, FALSE);
}

gboolean zm_config_load(ZmConfig *cfg, const char *path, GError **error)
{
    if (cfg == NULL || path == NULL || *path == '\0') {
        g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
                    "Invalid config path");
        return FALSE;
    }
    if (!g_file_test(path, G_FILE_TEST_EXISTS)) {
        return TRUE; /* defaults are already in place */
    }
    char *contents = NULL;
    gsize length = 0;
    if (!g_file_get_contents(path, &contents, &length, error)) {
        return FALSE;
    }
    gboolean ok = zm_config_parse_string(cfg, contents, error);
    g_free(contents);
    return ok;
}

gboolean zm_config_save(const ZmConfig *cfg, const char *path, GError **error)
{
    if (cfg == NULL || path == NULL || *path == '\0') {
        g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
                    "Invalid config path");
        return FALSE;
    }
    char *dir = g_path_get_dirname(path);
    gboolean ok = zm_paths_ensure_dir(dir, error);
    g_free(dir);
    if (!ok) {
        return FALSE;
    }
    char *text = zm_config_to_string(cfg);
    gboolean written = g_file_set_contents(path, text, -1, error);
    g_free(text);
    return written;
}

/* ------------------------------------------------------------------------- */
/* Hotkeys                                                                   */
/* ------------------------------------------------------------------------- */

const char *zm_config_get_hotkey(const ZmConfig *cfg, ZmActionId id)
{
    if (cfg == NULL || id < 0 || id >= ZM_ACTION_COUNT) {
        return "";
    }
    if (cfg->hotkeys[id] != NULL && cfg->hotkeys[id][0] != '\0') {
        return cfg->hotkeys[id];
    }
    return zm_hotkey_default_key(id);
}

void zm_config_set_hotkey(ZmConfig *cfg, ZmActionId id, const char *key)
{
    if (cfg == NULL || id < 0 || id >= ZM_ACTION_COUNT) {
        return;
    }
    g_free(cfg->hotkeys[id]);
    if (key == NULL || *key == '\0') {
        cfg->hotkeys[id] = g_strdup(zm_hotkey_default_key(id));
    } else {
        cfg->hotkeys[id] = g_strdup(key);
    }
}

void zm_config_reset_hotkeys(ZmConfig *cfg)
{
    if (cfg == NULL) {
        return;
    }
    for (int i = 0; i < ZM_ACTION_COUNT; ++i) {
        zm_config_set_hotkey(cfg, (ZmActionId)i, NULL);
    }
}
