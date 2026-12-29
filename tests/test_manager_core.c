/*
 * test_manager_core.c - Unit tests for the pure manager modules.
 *
 * Built as a native Linux test binary by `make test`. Covers path conversion,
 * INI config parsing/serialization, map registry scanning, launch argv/env
 * construction, shell quoting, monkeytoy editing and basic process checks.
 * No X11 display or GTK is required.
 */
#include <glib.h>
#include <glib/gstdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "zm_actions.h"
#include "zm_config.h"
#include "zm_launch.h"
#include "zm_maps.h"
#include "zm_paths.h"
#include "zm_process.h"

/* ------------------------------------------------------------------------- */
/* helpers                                                                   */
/* ------------------------------------------------------------------------- */

static gboolean argv_contains(char **argv, const char *needle)
{
    for (int i = 0; argv != NULL && argv[i] != NULL; ++i) {
        if (strcmp(argv[i], needle) == 0) {
            return TRUE;
        }
    }
    return FALSE;
}

static int argv_index(char **argv, const char *needle)
{
    for (int i = 0; argv != NULL && argv[i] != NULL; ++i) {
        if (strcmp(argv[i], needle) == 0) {
            return i;
        }
    }
    return -1;
}

static void remove_tree(const char *path)
{
    GStatBuf st;
    if (g_stat(path, &st) != 0) {
        return;
    }
    if (S_ISDIR(st.st_mode)) {
        GDir *dir = g_dir_open(path, 0, NULL);
        if (dir != NULL) {
            const char *name = NULL;
            while ((name = g_dir_read_name(dir)) != NULL) {
                char *child = g_build_filename(path, name, NULL);
                remove_tree(child);
                g_free(child);
            }
            g_dir_close(dir);
        }
        g_rmdir(path);
    } else {
        g_unlink(path);
    }
}

static char *make_fake_game_dir(void)
{
    GError *error = NULL;
    char *root = g_dir_make_tmp("zm-test-XXXXXX", &error);
    g_assert_no_error(error);
    g_assert_nonnull(root);
    char *zone = g_build_filename(root, "zone", "Common", NULL);
    g_assert_cmpint(g_mkdir_with_parents(zone, 0755), ==, 0);
    const char *files[] = {
        "zombie_theater.ff", "zombie_pentagon.ff", "zombietron.ff",
        "zombie_coast.ff", "zombie_coast_patch.ff", "zombie_custom_test.ff",
        "common_zombie.ff", "not_a_map.txt"
    };
    for (guint i = 0; i < G_N_ELEMENTS(files); ++i) {
        char *p = g_build_filename(zone, files[i], NULL);
        g_assert_true(g_file_set_contents(p, "x", 1, NULL));
        g_free(p);
    }
    g_free(zone);
    return root;
}

/* ------------------------------------------------------------------------- */
/* paths                                                                     */
/* ------------------------------------------------------------------------- */

static void test_paths_to_wine(void)
{
    char *w = zm_paths_to_wine("/home/reich/My Games/Black Ops");
    g_assert_cmpstr(w, ==, "Z:\\home\\reich\\My Games\\Black Ops");
    g_free(w);

    /* Existing drive paths are returned unchanged. */
    w = zm_paths_to_wine("C:\\windows\\system32");
    g_assert_cmpstr(w, ==, "C:\\windows\\system32");
    g_free(w);

    w = zm_paths_to_wine(NULL);
    g_assert_cmpstr(w, ==, "");
    g_free(w);
}

static void test_paths_expand_and_join(void)
{
    char *expanded = zm_paths_expand("~/wine");
    char *expected = g_build_filename(g_get_home_dir(), "wine", NULL);
    g_assert_cmpstr(expanded, ==, expected);
    g_free(expanded);
    g_free(expected);

    expanded = zm_paths_expand("~other/x");
    g_assert_cmpstr(expanded, ==, "~other/x");
    g_free(expanded);

    char *joined = zm_paths_join("/tmp/a", "b");
    g_assert_cmpstr(joined, ==, "/tmp/a/b");
    g_free(joined);
}

/* ------------------------------------------------------------------------- */
/* config                                                                    */
/* ------------------------------------------------------------------------- */

static void test_config_defaults_and_parse(void)
{
    ZmConfig *cfg = zm_config_new();
    g_assert_true(cfg->inject_overlay);
    g_assert_true(cfg->fullscreen);
    g_assert_true(cfg->enable_console);
    g_assert_cmpstr(cfg->wine_binary, ==, "wine");
    g_assert_cmpstr(zm_config_get_hotkey(cfg, ZM_ACTION_TOGGLE_MENU), ==, "+");
    g_assert_cmpstr(zm_config_get_hotkey(cfg, ZM_ACTION_GOD_MODE), ==, "F1");
    g_assert_cmpstr(zm_config_get_hotkey(cfg, ZM_ACTION_QUICK_RESTART), ==, "F12");
    g_assert_false(cfg->player_super_jump);
    g_assert_cmpfloat_with_epsilon(cfg->player_jump_mult, 2.0, 0.001);
    g_assert_cmpfloat_with_epsilon(cfg->player_melee_width_mult, 1.0, 0.001);
    g_assert_cmpfloat_with_epsilon(cfg->player_sprint_speed_scale, 1.5, 0.001);
    g_assert_cmpfloat_with_epsilon(cfg->player_back_speed_scale, 0.7, 0.001);
    g_assert_cmpfloat_with_epsilon(cfg->player_strafe_speed_scale, 0.8, 0.001);
    g_assert_cmpint(cfg->triggerbot_burst, ==, 1);
    g_assert_cmpint(cfg->triggerbot_burst_gap_ms, ==, 90);
    g_assert_false(cfg->chams_enabled);
    g_assert_cmpint(cfg->chams_color, ==, 0);
    g_assert_true(cfg->chams_through_walls);
    g_assert_false(cfg->shoot_through_walls);
    g_assert_false(cfg->guide_enabled);
    g_assert_cmpstr(cfg->guide_title, ==, "");
    g_assert_cmpstr(cfg->guide_text, ==, "");
    g_assert_false(cfg->guide_status);
    g_assert_cmpint(cfg->guide_autoshot_ms, ==, 0);
    g_assert_cmpfloat_with_epsilon(cfg->camera_fov, 65.0, 0.001);
    g_assert_false(cfg->camera_third_person);
    g_assert_cmpfloat_with_epsilon(cfg->camera_third_person_range, 120.0, 0.001);

    const char *ini =
        "; comment\n"
        "[general]\n"
        "game_dir=/tmp/My Games/BO\n"
        "wine_prefix='~/custom prefix'\n"
        "wine_binary=/usr/bin/wine\n"
        "last_map=zombie_pentagon\n"
        "inject_overlay=0\n"
        "fullscreen=false\n"
        "enable_console=off\n"
        "theme=emerald\n"
        "[overlay]\n"
        "overlay_scale=1.5\n"
        "overlay_opacity=9.0\n" /* clamped to 1.0 */
        "show_fps=yes\n"
        "[aimbot]\n"
        "aimbot_enabled=1\n"
        "aimbot_ads_only=0\n"
        "aimbot_headshot=0\n"
        "aimbot_fov=33.5\n"
        "aimbot_max_distance=1234\n"
        "aimbot_smoothing=0.75\n"
        "aimbot_target_mode=2\n"
        "aimbot_lead_ms=120\n"
        "aimbot_jitter=1.50\n"
        "triggerbot_enabled=1\n"
        "triggerbot_delay_ms=80\n"
        "triggerbot_chance=55\n"
        "triggerbot_burst=4\n"
        "triggerbot_burst_gap_ms=150\n"
        "[esp]\n"
        "esp_enabled=yes\n"
        "esp_boxes=0\n"
        "esp_health=1\n"
        "esp_distance=0\n"
        "esp_snaplines=1\n"
        "esp_max_distance=2345\n"
        "esp_health_bars=0\n"
        "esp_names=0\n"
        "esp_radar=1\n"
        "esp_crosshair=1\n"
        "esp_fov_circle=0\n"
        "esp_fullbright=1\n"
        "esp_nofog=1\n"
        "[player]\n"
        "player_speed_mult=2.25\n"
        "player_no_fall_damage=1\n"
        "player_infinite_sprint=1\n"
        "player_melee_mult=3.50\n"
        "player_no_recoil=1\n"
        "player_no_sway=1\n"
        "player_super_jump=1\n"
        "player_jump_mult=3.25\n"
        "player_melee_width_mult=2.50\n"
        "player_sprint_speed_scale=2.25\n"
        "player_back_speed_scale=1.10\n"
        "player_strafe_speed_scale=1.20\n"
        "[camera]\n"
        "camera_fov=95.5\n"
        "camera_third_person=1\n"
        "camera_third_person_range=210\n"
        "[chams]\n"
        "chams_enabled=1\n"
        "chams_color=4\n"
        "chams_through_walls=0\n"
        "[guide]\n"
        "guide_enabled=1\n"
        "guide_title=Test Chams\n"
        "guide_text=Step one|Step two\n"
        "guide_status=1\n"
        "guide_autoshot_ms=750\n"
        "[weapons]\n"
        "unlimited_ammo=1\n"
        "magazine_size=123\n"
        "shoot_through_walls=1\n"
        "[zombies]\n"
        "zombie_health_multiplier=3.50\n"
        "zombie_damage_multiplier=12.0\n"
        "[hotkeys]\n"
        "toggle_menu=F8\n"
        "god_mode=Ctrl+G\n"
        "unknown_action=Q\n"
        "[ignored]\n"
        "foo=bar\n";
    GError *error = NULL;
    g_assert_true(zm_config_parse_string(cfg, ini, &error));
    g_assert_no_error(error);
    g_assert_cmpstr(cfg->game_dir, ==, "/tmp/My Games/BO");
    g_assert_true(g_str_has_suffix(cfg->wine_prefix, "custom prefix"));
    g_assert_cmpstr(cfg->wine_binary, ==, "/usr/bin/wine");
    g_assert_cmpstr(cfg->last_map, ==, "zombie_pentagon");
    g_assert_false(cfg->inject_overlay);
    g_assert_false(cfg->fullscreen);
    g_assert_false(cfg->enable_console);
    g_assert_cmpstr(cfg->theme, ==, "emerald");
    g_assert_cmpfloat_with_epsilon(cfg->overlay_scale, 1.5, 0.001);
    g_assert_cmpfloat_with_epsilon(cfg->overlay_opacity, 1.0, 0.001);
    g_assert_true(cfg->show_fps);
    g_assert_true(cfg->aimbot_enabled);
    g_assert_false(cfg->aimbot_ads_only);
    g_assert_false(cfg->aimbot_headshot);
    g_assert_cmpfloat_with_epsilon(cfg->aimbot_fov, 33.5, 0.001);
    g_assert_cmpfloat_with_epsilon(cfg->aimbot_max_distance, 1234.0, 0.001);
    g_assert_cmpfloat_with_epsilon(cfg->aimbot_smoothing, 0.75, 0.001);
    g_assert_true(cfg->esp_enabled);
    g_assert_false(cfg->esp_boxes);
    g_assert_true(cfg->esp_health);
    g_assert_false(cfg->esp_distance);
    g_assert_true(cfg->esp_snaplines);
    g_assert_cmpfloat_with_epsilon(cfg->esp_max_distance, 2345.0, 0.001);
    g_assert_cmpint(cfg->aimbot_target_mode, ==, 2);
    g_assert_cmpfloat_with_epsilon(cfg->aimbot_lead_ms, 120.0, 0.001);
    g_assert_cmpfloat_with_epsilon(cfg->aimbot_jitter, 1.5, 0.001);
    g_assert_true(cfg->triggerbot_enabled);
    g_assert_cmpint(cfg->triggerbot_delay_ms, ==, 80);
    g_assert_cmpint(cfg->triggerbot_chance, ==, 55);
    g_assert_cmpint(cfg->triggerbot_burst, ==, 4);
    g_assert_cmpint(cfg->triggerbot_burst_gap_ms, ==, 150);
    g_assert_false(cfg->esp_health_bars);
    g_assert_false(cfg->esp_names);
    g_assert_true(cfg->esp_radar);
    g_assert_true(cfg->esp_crosshair);
    g_assert_false(cfg->esp_fov_circle);
    g_assert_true(cfg->esp_fullbright);
    g_assert_true(cfg->esp_nofog);
    g_assert_cmpfloat_with_epsilon(cfg->player_speed_mult, 2.25, 0.001);
    g_assert_true(cfg->player_no_fall_damage);
    g_assert_true(cfg->player_infinite_sprint);
    g_assert_cmpfloat_with_epsilon(cfg->player_melee_mult, 3.5, 0.001);
    g_assert_true(cfg->player_no_recoil);
    g_assert_true(cfg->player_no_sway);
    g_assert_true(cfg->player_super_jump);
    g_assert_cmpfloat_with_epsilon(cfg->player_jump_mult, 3.25, 0.001);
    g_assert_cmpfloat_with_epsilon(cfg->player_melee_width_mult, 2.5, 0.001);
    g_assert_cmpfloat_with_epsilon(cfg->player_sprint_speed_scale, 2.25, 0.001);
    g_assert_cmpfloat_with_epsilon(cfg->player_back_speed_scale, 1.1, 0.001);
    g_assert_cmpfloat_with_epsilon(cfg->player_strafe_speed_scale, 1.2, 0.001);
    g_assert_cmpfloat_with_epsilon(cfg->camera_fov, 95.5, 0.001);
    g_assert_true(cfg->camera_third_person);
    g_assert_cmpfloat_with_epsilon(cfg->camera_third_person_range, 210.0, 0.001);
    g_assert_true(cfg->chams_enabled);
    g_assert_cmpint(cfg->chams_color, ==, 4);
    g_assert_false(cfg->chams_through_walls);
    g_assert_true(cfg->guide_enabled);
    g_assert_cmpstr(cfg->guide_title, ==, "Test Chams");
    g_assert_cmpstr(cfg->guide_text, ==, "Step one|Step two");
    g_assert_true(cfg->guide_status);
    g_assert_cmpint(cfg->guide_autoshot_ms, ==, 750);
    g_assert_true(cfg->shoot_through_walls);
    g_assert_true(cfg->unlimited_ammo);
    g_assert_cmpint(cfg->magazine_size, ==, 123);
    g_assert_cmpfloat_with_epsilon(cfg->zombie_health_multiplier, 3.5, 0.001);
    g_assert_cmpfloat_with_epsilon(cfg->zombie_damage_multiplier, 12.0, 0.001);
    g_assert_cmpstr(zm_config_get_hotkey(cfg, ZM_ACTION_TOGGLE_MENU), ==, "F8");
    g_assert_cmpstr(zm_config_get_hotkey(cfg, ZM_ACTION_GOD_MODE), ==, "Ctrl+G");
    /* Unspecified hotkey keeps its default. */
    g_assert_cmpstr(zm_config_get_hotkey(cfg, ZM_ACTION_NOCLIP), ==, "F2");

    zm_config_free(cfg);
}

static void test_config_roundtrip_and_hotkeys(void)
{
    ZmConfig *cfg = zm_config_new();
    g_free(cfg->game_dir);
    cfg->game_dir = g_strdup("/tmp/game dir");
    cfg->inject_overlay = FALSE;
    cfg->show_fps = TRUE;
    cfg->overlay_opacity = 0.8;
    cfg->aimbot_enabled = TRUE;
    cfg->aimbot_fov = 28.0;
    cfg->esp_enabled = TRUE;
    cfg->esp_snaplines = TRUE;
    cfg->unlimited_ammo = TRUE;
    cfg->magazine_size = 77;
    cfg->zombie_health_multiplier = 2.5;
    cfg->zombie_damage_multiplier = 25.0;
    cfg->aimbot_target_mode = 1;
    cfg->aimbot_lead_ms = 80.0;
    cfg->aimbot_jitter = 2.0;
    cfg->triggerbot_enabled = TRUE;
    cfg->triggerbot_delay_ms = 100;
    cfg->triggerbot_chance = 75;
    cfg->esp_health_bars = TRUE;
    cfg->esp_names = FALSE;
    cfg->esp_radar = TRUE;
    cfg->esp_crosshair = TRUE;
    cfg->esp_fov_circle = FALSE;
    cfg->esp_fullbright = TRUE;
    cfg->esp_nofog = TRUE;
    cfg->player_speed_mult = 1.75;
    cfg->player_no_fall_damage = TRUE;
    cfg->player_infinite_sprint = TRUE;
    cfg->player_melee_mult = 2.0;
    cfg->player_no_recoil = TRUE;
    cfg->player_no_sway = TRUE;
    cfg->player_super_jump = TRUE;
    cfg->player_jump_mult = 2.75;
    cfg->player_melee_width_mult = 1.5;
    cfg->player_sprint_speed_scale = 2.25;
    cfg->player_back_speed_scale = 1.1;
    cfg->player_strafe_speed_scale = 1.2;
    cfg->triggerbot_burst = 3;
    cfg->triggerbot_burst_gap_ms = 160;
    cfg->chams_enabled = TRUE;
    cfg->chams_color = 2;
    cfg->chams_through_walls = FALSE;
    cfg->shoot_through_walls = TRUE;
    cfg->guide_enabled = TRUE;
    g_free(cfg->guide_title);
    cfg->guide_title = g_strdup("Guide title");
    g_free(cfg->guide_text);
    cfg->guide_text = g_strdup("Line A|Line B");
    cfg->guide_status = TRUE;
    cfg->guide_autoshot_ms = 500;
    cfg->camera_fov = 100.0;
    cfg->camera_third_person = TRUE;
    cfg->camera_third_person_range = 230.0;
    zm_config_set_hotkey(cfg, ZM_ACTION_GOD_MODE, "Shift+F1");

    char *text = zm_config_to_string(cfg);
    g_assert_nonnull(strstr(text, "game_dir=/tmp/game dir"));
    g_assert_nonnull(strstr(text, "inject_overlay=0"));
    g_assert_nonnull(strstr(text, "god_mode=Shift+F1"));
    g_assert_nonnull(strstr(text, "[aimbot]"));
    g_assert_nonnull(strstr(text, "aimbot_enabled=1"));
    g_assert_nonnull(strstr(text, "aimbot_fov=28.0"));
    g_assert_nonnull(strstr(text, "[esp]"));
    g_assert_nonnull(strstr(text, "esp_enabled=1"));
    g_assert_nonnull(strstr(text, "esp_snaplines=1"));
    g_assert_nonnull(strstr(text, "[weapons]"));
    g_assert_nonnull(strstr(text, "unlimited_ammo=1"));
    g_assert_nonnull(strstr(text, "magazine_size=77"));
    g_assert_nonnull(strstr(text, "[zombies]"));
    g_assert_nonnull(strstr(text, "zombie_health_multiplier=2.50"));
    g_assert_nonnull(strstr(text, "zombie_damage_multiplier=25.00"));
    g_assert_nonnull(strstr(text, "aimbot_target_mode=1"));
    g_assert_nonnull(strstr(text, "aimbot_lead_ms=80"));
    g_assert_nonnull(strstr(text, "aimbot_jitter=2.00"));
    g_assert_nonnull(strstr(text, "triggerbot_enabled=1"));
    g_assert_nonnull(strstr(text, "triggerbot_delay_ms=100"));
    g_assert_nonnull(strstr(text, "triggerbot_chance=75"));
    g_assert_nonnull(strstr(text, "esp_health_bars=1"));
    g_assert_nonnull(strstr(text, "esp_names=0"));
    g_assert_nonnull(strstr(text, "esp_radar=1"));
    g_assert_nonnull(strstr(text, "esp_crosshair=1"));
    g_assert_nonnull(strstr(text, "esp_fov_circle=0"));
    g_assert_nonnull(strstr(text, "esp_fullbright=1"));
    g_assert_nonnull(strstr(text, "esp_nofog=1"));
    g_assert_nonnull(strstr(text, "[player]"));
    g_assert_nonnull(strstr(text, "player_speed_mult=1.75"));
    g_assert_nonnull(strstr(text, "player_no_fall_damage=1"));
    g_assert_nonnull(strstr(text, "player_infinite_sprint=1"));
    g_assert_nonnull(strstr(text, "player_melee_mult=2.00"));
    g_assert_nonnull(strstr(text, "player_no_recoil=1"));
    g_assert_nonnull(strstr(text, "player_no_sway=1"));
    g_assert_nonnull(strstr(text, "player_super_jump=1"));
    g_assert_nonnull(strstr(text, "player_jump_mult=2.75"));
    g_assert_nonnull(strstr(text, "player_melee_width_mult=1.50"));
    g_assert_nonnull(strstr(text, "player_sprint_speed_scale=2.25"));
    g_assert_nonnull(strstr(text, "player_back_speed_scale=1.10"));
    g_assert_nonnull(strstr(text, "player_strafe_speed_scale=1.20"));
    g_assert_nonnull(strstr(text, "triggerbot_burst=3"));
    g_assert_nonnull(strstr(text, "triggerbot_burst_gap_ms=160"));
    g_assert_nonnull(strstr(text, "[chams]"));
    g_assert_nonnull(strstr(text, "chams_enabled=1"));
    g_assert_nonnull(strstr(text, "chams_color=2"));
    g_assert_nonnull(strstr(text, "chams_through_walls=0"));
    g_assert_nonnull(strstr(text, "shoot_through_walls=1"));
    g_assert_nonnull(strstr(text, "[guide]"));
    g_assert_nonnull(strstr(text, "guide_enabled=1"));
    g_assert_nonnull(strstr(text, "guide_title=Guide title"));
    g_assert_nonnull(strstr(text, "guide_text=Line A|Line B"));
    g_assert_nonnull(strstr(text, "guide_status=1"));
    g_assert_nonnull(strstr(text, "guide_autoshot_ms=500"));
    g_assert_nonnull(strstr(text, "[camera]"));
    g_assert_nonnull(strstr(text, "camera_fov=100.0"));
    g_assert_nonnull(strstr(text, "camera_third_person=1"));
    g_assert_nonnull(strstr(text, "camera_third_person_range=230"));

    ZmConfig *parsed = zm_config_new();
    GError *error = NULL;
    g_assert_true(zm_config_parse_string(parsed, text, &error));
    g_assert_no_error(error);
    g_assert_cmpstr(parsed->game_dir, ==, "/tmp/game dir");
    g_assert_false(parsed->inject_overlay);
    g_assert_true(parsed->show_fps);
    g_assert_cmpfloat_with_epsilon(parsed->overlay_opacity, 0.8, 0.001);
    g_assert_true(parsed->aimbot_enabled);
    g_assert_cmpfloat_with_epsilon(parsed->aimbot_fov, 28.0, 0.001);
    g_assert_true(parsed->esp_enabled);
    g_assert_true(parsed->esp_snaplines);
    g_assert_true(parsed->unlimited_ammo);
    g_assert_cmpint(parsed->magazine_size, ==, 77);
    g_assert_cmpfloat_with_epsilon(parsed->zombie_health_multiplier, 2.5, 0.001);
    g_assert_cmpfloat_with_epsilon(parsed->zombie_damage_multiplier, 25.0, 0.001);
    g_assert_cmpint(parsed->aimbot_target_mode, ==, 1);
    g_assert_cmpfloat_with_epsilon(parsed->aimbot_lead_ms, 80.0, 0.001);
    g_assert_cmpfloat_with_epsilon(parsed->aimbot_jitter, 2.0, 0.001);
    g_assert_true(parsed->triggerbot_enabled);
    g_assert_cmpint(parsed->triggerbot_delay_ms, ==, 100);
    g_assert_cmpint(parsed->triggerbot_chance, ==, 75);
    g_assert_true(parsed->esp_health_bars);
    g_assert_false(parsed->esp_names);
    g_assert_true(parsed->esp_radar);
    g_assert_true(parsed->esp_crosshair);
    g_assert_false(parsed->esp_fov_circle);
    g_assert_true(parsed->esp_fullbright);
    g_assert_true(parsed->esp_nofog);
    g_assert_cmpfloat_with_epsilon(parsed->player_speed_mult, 1.75, 0.001);
    g_assert_true(parsed->player_no_fall_damage);
    g_assert_true(parsed->player_infinite_sprint);
    g_assert_cmpfloat_with_epsilon(parsed->player_melee_mult, 2.0, 0.001);
    g_assert_true(parsed->player_no_recoil);
    g_assert_true(parsed->player_no_sway);
    g_assert_true(parsed->player_super_jump);
    g_assert_cmpfloat_with_epsilon(parsed->player_jump_mult, 2.75, 0.001);
    g_assert_cmpfloat_with_epsilon(parsed->player_melee_width_mult, 1.5, 0.001);
    g_assert_cmpfloat_with_epsilon(parsed->player_sprint_speed_scale, 2.25, 0.001);
    g_assert_cmpfloat_with_epsilon(parsed->player_back_speed_scale, 1.1, 0.001);
    g_assert_cmpfloat_with_epsilon(parsed->player_strafe_speed_scale, 1.2, 0.001);
    g_assert_cmpint(parsed->triggerbot_burst, ==, 3);
    g_assert_cmpint(parsed->triggerbot_burst_gap_ms, ==, 160);
    g_assert_true(parsed->chams_enabled);
    g_assert_cmpint(parsed->chams_color, ==, 2);
    g_assert_false(parsed->chams_through_walls);
    g_assert_true(parsed->shoot_through_walls);
    g_assert_true(parsed->guide_enabled);
    g_assert_cmpstr(parsed->guide_title, ==, "Guide title");
    g_assert_cmpstr(parsed->guide_text, ==, "Line A|Line B");
    g_assert_true(parsed->guide_status);
    g_assert_cmpint(parsed->guide_autoshot_ms, ==, 500);
    g_assert_cmpfloat_with_epsilon(parsed->camera_fov, 100.0, 0.001);
    g_assert_true(parsed->camera_third_person);
    g_assert_cmpfloat_with_epsilon(parsed->camera_third_person_range, 230.0, 0.001);
    g_assert_cmpstr(zm_config_get_hotkey(parsed, ZM_ACTION_GOD_MODE), ==, "Shift+F1");

    /* Empty key resets to shared default; reset restores all defaults. */
    zm_config_set_hotkey(parsed, ZM_ACTION_GOD_MODE, "");
    g_assert_cmpstr(zm_config_get_hotkey(parsed, ZM_ACTION_GOD_MODE), ==, "F1");
    zm_config_set_hotkey(parsed, ZM_ACTION_NOCLIP, "Alt+N");
    zm_config_reset_hotkeys(parsed);
    g_assert_cmpstr(zm_config_get_hotkey(parsed, ZM_ACTION_NOCLIP), ==, "F2");

    g_free(text);
    zm_config_free(parsed);
    zm_config_free(cfg);
}

static void test_config_load_save_missing(void)
{
    GError *error = NULL;
    char *dir = g_dir_make_tmp("zm-cfg-XXXXXX", &error);
    g_assert_no_error(error);
    char *path = g_build_filename(dir, "cfg.ini", NULL);

    ZmConfig *cfg = zm_config_new();
    /* Missing file leaves defaults and returns TRUE. */
    g_assert_true(zm_config_load(cfg, path, &error));
    g_assert_no_error(error);

    g_free(cfg->wine_prefix);
    cfg->wine_prefix = g_strdup("/tmp/prefix");
    g_assert_true(zm_config_save(cfg, path, &error));
    g_assert_no_error(error);

    ZmConfig *loaded = zm_config_new();
    g_assert_true(zm_config_load(loaded, path, &error));
    g_assert_no_error(error);
    g_assert_cmpstr(loaded->wine_prefix, ==, "/tmp/prefix");

    zm_config_free(loaded);
    zm_config_free(cfg);
    g_free(path);
    remove_tree(dir);
    g_free(dir);
}

static void test_config_parse_bool(void)
{
    g_assert_true(zm_config_parse_bool("1", FALSE));
    g_assert_true(zm_config_parse_bool("TRUE", FALSE));
    g_assert_true(zm_config_parse_bool("yes", FALSE));
    g_assert_true(zm_config_parse_bool("on", FALSE));
    g_assert_false(zm_config_parse_bool("0", TRUE));
    g_assert_false(zm_config_parse_bool("false", TRUE));
    g_assert_false(zm_config_parse_bool("off", TRUE));
    g_assert_true(zm_config_parse_bool("garbage", TRUE));
    g_assert_false(zm_config_parse_bool(NULL, FALSE));
}

/* ------------------------------------------------------------------------- */
/* maps                                                                      */
/* ------------------------------------------------------------------------- */

static void test_maps_scan_and_detect(void)
{
    char *game = make_fake_game_dir();
    ZmMapRegistry *reg = zm_maps_new();
    g_assert_cmpuint(zm_maps_count(reg), ==, 11); /* 3 base + 8 known DLC */
    g_assert_true(zm_maps_scan(reg, game));

    const ZmMapInfo *kino = zm_maps_find(reg, "zombie_theater");
    g_assert_nonnull(kino);
    g_assert_true(kino->installed);
    g_assert_false(kino->dlc);
    g_assert_nonnull(zm_maps_find(reg, "zombie_pentagon"));
    g_assert_true(zm_maps_find(reg, "zombie_pentagon")->installed);
    g_assert_true(zm_maps_find(reg, "zombietron")->installed);

    /* DLC map not present stays uninstalled. */
    const ZmMapInfo *moon = zm_maps_find(reg, "zombie_moon");
    g_assert_nonnull(moon);
    g_assert_false(moon->installed);
    g_assert_true(moon->dlc);

    /* Call of the Dead uses its retail zone name zombie_coast.ff, and patch
     * overlays must never be exposed as separate maps. */
    const ZmMapInfo *coast = zm_maps_find(reg, "zombie_coast");
    g_assert_nonnull(coast);
    g_assert_true(coast->installed);
    g_assert_true(coast->dlc);
    g_assert_null(zm_maps_find(reg, "zombie_coast_patch"));

    /* Unknown zombie_*.ff is discovered with prettified title. */
    const ZmMapInfo *custom = zm_maps_find(reg, "zombie_custom_test");
    g_assert_nonnull(custom);
    g_assert_true(custom->installed);
    g_assert_false(custom->builtin);
    g_assert_cmpstr(custom->title, ==, "Custom Test");
    g_assert_cmpstr(zm_maps_default(reg)->id, ==, "zombie_theater");

    /* Scanning a non-existent directory returns FALSE without crashing. */
    g_assert_false(zm_maps_scan(reg, "/tmp/definitely-not-a-blackops-dir"));
    g_assert_false(zm_maps_find(reg, "zombie_theater")->installed);

    zm_maps_free(reg);
    remove_tree(game);
    g_free(game);
}

/* ------------------------------------------------------------------------- */
/* launch                                                                    */
/* ------------------------------------------------------------------------- */

static void fill_options(ZmLaunchOptions *opt, const char *map_id)
{
    memset(opt, 0, sizeof(*opt));
    opt->game_dir = "/tmp/My Games/Black Ops";
    opt->wine_prefix = "~/.wine";
    opt->wine_binary = "wine";
    opt->map_id = map_id;
    opt->injector_path = "/tmp/bin/injector.exe";
    opt->dll_path = "/tmp/bin/zombies_modmenu.dll";
    opt->config_path = "/tmp/cfg/config.ini";
    opt->mod_log_path = "/tmp/state/modmenu.log";
    opt->injector_log_path = "/tmp/state/injector.log";
    opt->fullscreen = TRUE;
    opt->enable_console = TRUE;
    opt->inject_overlay = TRUE;
    opt->wait_seconds = 30;
}

static void test_launch_game_argv_direct_map(void)
{
    ZmLaunchOptions opt;
    fill_options(&opt, "zombie_theater");
    char **argv = zm_launch_build_game_argv(&opt);
    g_assert_cmpstr(argv[0], ==, "wine");
    g_assert_cmpstr(argv[1], ==, "BlackOps.exe");
    /* Map loading is initiated by the overlay after the frontend is ready;
     * the argv therefore has no +map/+devmap, only fullscreen/console setup. */
    g_assert_false(argv_contains(argv, "+map"));
    g_assert_false(argv_contains(argv, "+devmap"));
    g_assert_true(argv_contains(argv, "monkeytoy"));
    g_assert_true(argv_contains(argv, "r_fullscreen"));
    g_strfreev(argv);
}

static void test_launch_game_argv_menu_and_options(void)
{
    ZmLaunchOptions opt;
    fill_options(&opt, NULL);
    opt.enable_console = FALSE;
    opt.fullscreen = FALSE;
    char **argv = zm_launch_build_game_argv(&opt);
    g_assert_false(argv_contains(argv, "+map"));
    g_assert_false(argv_contains(argv, "monkeytoy"));
    int fs = argv_index(argv, "r_fullscreen");
    g_assert_cmpint(fs, >, 0);
    g_assert_cmpstr(argv[fs + 1], ==, "0");
    g_strfreev(argv);
}

static void test_launch_injector_argv(void)
{
    ZmLaunchOptions opt;
    fill_options(&opt, "zombie_pentagon");
    char **argv = zm_launch_build_injector_argv(&opt);
    g_assert_cmpstr(argv[0], ==, "wine");
    g_assert_true(argv_contains(argv, "--wait"));
    g_assert_true(argv_contains(argv, "--process"));
    g_assert_true(argv_contains(argv, "BlackOps.exe"));
    g_assert_true(argv_contains(argv, "30"));
    g_assert_true(argv_contains(argv, "--dll"));
    g_assert_true(argv_contains(argv, "Z:\\tmp\\bin\\zombies_modmenu.dll"));
    g_assert_true(argv_contains(argv, "--log"));
    g_assert_true(argv_contains(argv, "Z:\\tmp\\state\\injector.log"));
    g_strfreev(argv);
}

static void test_launch_env(void)
{
    ZmLaunchOptions opt;
    fill_options(&opt, "zombie_theater");
    char **env = zm_launch_build_env(&opt);
    const char *prefix = g_environ_getenv(env, "WINEPREFIX");
    g_assert_nonnull(prefix);
    g_assert_true(g_str_has_suffix(prefix, ".wine"));
    g_assert_cmpstr(g_environ_getenv(env, ZM_ENV_CONFIG), ==,
                    "Z:\\tmp\\cfg\\config.ini");
    g_assert_cmpstr(g_environ_getenv(env, ZM_ENV_LOG), ==,
                    "Z:\\tmp\\state\\modmenu.log");
    g_assert_cmpstr(g_environ_getenv(env, "ZOMBIES_MANAGER_START_MAP"), ==,
                    "zombie_theater");
    g_assert_cmpstr(g_environ_getenv(env, "ZOMBIES_MANAGER_FORCE_CONSOLE"), ==, "1");
    const char *overrides = g_environ_getenv(env, "WINEDLLOVERRIDES");
    g_assert_nonnull(overrides);
    g_assert_nonnull(strstr(overrides, "xactengine2_7=n,b"));
    g_assert_nonnull(strstr(overrides, "xaudio2_7=n,b"));

    /* Main-menu launches do not set the auto-map environment. */
    opt.map_id = NULL;
    char **menu_env = zm_launch_build_env(&opt);
    g_assert_null(g_environ_getenv(menu_env, "ZOMBIES_MANAGER_START_MAP"));
    g_strfreev(menu_env);
    g_strfreev(env);
}

static void test_launch_print_and_quote(void)
{
    char *q = zm_launch_shell_quote("a b'c");
    g_assert_cmpstr(q, ==, "'a b'\"'\"'c'");
    g_free(q);

    q = zm_launch_shell_quote("simple-flag");
    g_assert_cmpstr(q, ==, "simple-flag");
    g_free(q);

    ZmLaunchOptions opt;
    fill_options(&opt, "zombie_pentagon");
    char *text = zm_launch_print_command(&opt);
    g_assert_nonnull(strstr(text, "WINEPREFIX="));
    g_assert_nonnull(strstr(text, "ZOMBIES_MANAGER_CONFIG="));
    g_assert_nonnull(strstr(text, "ZOMBIES_MANAGER_START_MAP=zombie_pentagon"));
    g_assert_nonnull(strstr(text, "monkeytoy"));
    g_assert_nonnull(strstr(text, "r_fullscreen"));
    g_free(text);
}

static void test_launch_monkeytoy(void)
{
    GError *error = NULL;
    char *game = g_dir_make_tmp("zm-game-XXXXXX", &error);
    g_assert_no_error(error);
    char *players = g_build_filename(game, "players", NULL);
    g_assert_cmpint(g_mkdir_with_parents(players, 0755), ==, 0);
    char *cfg_path = g_build_filename(players, "config.cfg", NULL);
    g_assert_true(g_file_set_contents(cfg_path,
        "// generated\nseta monkeytoy \"1\"\nseta name \"Tester\"\n", -1, NULL));

    g_assert_true(zm_launch_set_monkeytoy(game, TRUE, &error));
    g_assert_no_error(error);
    char *contents = NULL;
    g_assert_true(g_file_get_contents(cfg_path, &contents, NULL, NULL));
    g_assert_nonnull(strstr(contents, "seta monkeytoy \"0\""));
    g_assert_nonnull(strstr(contents, "seta name \"Tester\""));
    g_free(contents);

    g_assert_true(zm_launch_set_monkeytoy(game, FALSE, &error));
    g_assert_true(g_file_get_contents(cfg_path, &contents, NULL, NULL));
    g_assert_nonnull(strstr(contents, "seta monkeytoy \"1\""));
    g_free(contents);

    /* Missing config file is a silent no-op. */
    g_assert_true(zm_launch_set_monkeytoy("/tmp/zm-no-such-game", TRUE, &error));

    /* Graphics compatibility fixes rewrite DOF/blur dvars to 0 and preserve
     * unrelated lines. */
    g_assert_true(g_file_set_contents(cfg_path,
        "seta r_dof_enable \"1\"\nseta r_blur_allowed \"1\"\n"
        "seta r_motionblur_enable \"1\"\nseta name \"Tester\"\n", -1, NULL));
    g_assert_true(zm_launch_apply_wine_graphics_fixes(game, &error));
    g_assert_no_error(error);
    g_assert_true(g_file_get_contents(cfg_path, &contents, NULL, NULL));
    g_assert_nonnull(strstr(contents, "seta r_dof_enable \"0\""));
    g_assert_nonnull(strstr(contents, "seta r_blur_allowed \"0\""));
    g_assert_nonnull(strstr(contents, "seta r_motionblur_enable \"0\""));
    g_assert_nonnull(strstr(contents, "seta name \"Tester\""));
    g_free(contents);

    g_free(cfg_path);
    g_free(players);
    remove_tree(game);
    g_free(game);
}

/* ------------------------------------------------------------------------- */
/* process                                                                   */
/* ------------------------------------------------------------------------- */

static void test_process_self_and_invalid(void)
{
    g_assert_true(zm_process_is_running(getpid(), NULL));
    g_assert_false(zm_process_is_running(-1, NULL));
    g_assert_false(zm_process_is_running(99999999, NULL));

    /* Our own executable basename should be found through either comm or
     * cmdline fallback. */
    char *exe = g_file_read_link("/proc/self/exe", NULL);
    g_assert_nonnull(exe);
    char *base = g_path_get_basename(exe);
    pid_t pid = 0;
    g_assert_true(zm_process_find_pid(base, &pid));
    g_assert_cmpint((int)pid, ==, (int)getpid());
    g_free(base);
    g_free(exe);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/paths/to_wine", test_paths_to_wine);
    g_test_add_func("/paths/expand_join", test_paths_expand_and_join);
    g_test_add_func("/config/defaults_parse", test_config_defaults_and_parse);
    g_test_add_func("/config/roundtrip_hotkeys", test_config_roundtrip_and_hotkeys);
    g_test_add_func("/config/load_save", test_config_load_save_missing);
    g_test_add_func("/config/parse_bool", test_config_parse_bool);
    g_test_add_func("/maps/scan_detect", test_maps_scan_and_detect);
    g_test_add_func("/launch/game_argv_map", test_launch_game_argv_direct_map);
    g_test_add_func("/launch/game_argv_menu", test_launch_game_argv_menu_and_options);
    g_test_add_func("/launch/injector_argv", test_launch_injector_argv);
    g_test_add_func("/launch/env", test_launch_env);
    g_test_add_func("/launch/print_quote", test_launch_print_and_quote);
    g_test_add_func("/launch/monkeytoy", test_launch_monkeytoy);
    g_test_add_func("/process/self", test_process_self_and_invalid);
    return g_test_run();
}
