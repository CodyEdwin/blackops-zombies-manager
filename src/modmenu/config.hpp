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
    double      overlay_opacity = 0.94;
    bool        show_fps = false;
    std::string theme = "midnight";
    bool        console_enabled = true;

    void set_defaults();
};

/* Resolve config.ini from ZOMBIES_MANAGER_CONFIG, else %APPDATA%. */
std::string config_default_path();

/* Load values from cfg.path (defaults remain for missing keys). */
bool config_load(ZMConfig &cfg);

/* Persist only the [hotkeys] section or the overlay/theme keys. */
bool config_save_hotkeys(const ZMConfig &cfg);
bool config_save_overlay(const ZMConfig &cfg);

/* Utility exposed for tests and callers: trim ASCII whitespace. */
std::string zm_trim(const std::string &text);

#endif /* ZM_CONFIG_HPP */
