/*
 * config.cpp - Shared INI configuration reader/writer for the overlay.
 */
#include "config.hpp"

#include <windows.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace {

std::string lower_copy(const std::string &s)
{
    std::string out = s;
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });
    return out;
}

bool iequals(const std::string &a, const std::string &b)
{
    return lower_copy(a) == lower_copy(b);
}

void strip_quotes(std::string &s)
{
    if (s.size() >= 2 &&
        ((s.front() == '"' && s.back() == '"') ||
         (s.front() == '\'' && s.back() == '\''))) {
        s = s.substr(1, s.size() - 2);
    }
}

bool parse_bool(const std::string &value, bool fallback)
{
    std::string lower = lower_copy(value);
    if (lower == "1" || lower == "true" || lower == "yes" || lower == "on") {
        return true;
    }
    if (lower == "0" || lower == "false" || lower == "no" || lower == "off") {
        return false;
    }
    return fallback;
}

std::vector<std::string> read_lines(const std::string &path, bool &existed)
{
    std::vector<std::string> lines;
    std::ifstream in(path.c_str());
    existed = in.good();
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        lines.push_back(line);
    }
    return lines;
}

bool write_lines(const std::string &path, const std::vector<std::string> &lines)
{
    std::ofstream out(path.c_str(), std::ios::trunc);
    if (!out.good()) {
        return false;
    }
    for (const std::string &line : lines) {
        out << line << "\n";
    }
    out.flush();
    return out.good();
}

/*
 * Replace or append the listed key/value pairs inside [section], preserving
 * every other section and line in the file. If the file does not exist it is
 * created with just that section.
 */
bool update_ini(const std::string &path, const std::string &section,
                const std::vector<std::pair<std::string, std::string>> &updates)
{
    if (path.empty() || updates.empty()) {
        return false;
    }
    bool existed = false;
    std::vector<std::string> lines = read_lines(path, existed);
    std::vector<std::string> out;
    out.reserve(lines.size() + updates.size() + 2);
    std::vector<bool> done(updates.size(), false);
    bool section_found = false;
    bool in_section = false;

    auto all_done = [&]() {
        for (bool d : done) {
            if (!d) {
                return false;
            }
        }
        return true;
    };
    auto flush_missing = [&]() {
        for (size_t i = 0; i < updates.size(); ++i) {
            if (!done[i]) {
                out.push_back(updates[i].first + "=" + updates[i].second);
                done[i] = true;
            }
        }
    };

    for (const std::string &raw : lines) {
        std::string trimmed = zm_trim(raw);
        if (!trimmed.empty() && trimmed.front() == '[') {
            size_t close = trimmed.find(']');
            if (in_section) {
                flush_missing();
                in_section = false;
            }
            if (close != std::string::npos) {
                std::string name = zm_trim(trimmed.substr(1, close - 1));
                if (iequals(name, section)) {
                    section_found = true;
                    in_section = true;
                }
            }
            out.push_back(raw);
            continue;
        }
        if (in_section) {
            size_t eq = raw.find('=');
            if (eq != std::string::npos) {
                std::string key = zm_trim(raw.substr(0, eq));
                bool handled = false;
                for (size_t i = 0; i < updates.size(); ++i) {
                    if (iequals(key, updates[i].first)) {
                        out.push_back(updates[i].first + "=" + updates[i].second);
                        done[i] = true;
                        handled = true;
                        break;
                    }
                }
                if (handled) {
                    continue;
                }
            }
        }
        out.push_back(raw);
    }
    if (in_section) {
        flush_missing();
    }
    if (!section_found) {
        if (!out.empty() && !out.back().empty()) {
            out.push_back("");
        }
        out.push_back("[" + section + "]");
        for (const auto &kv : updates) {
            out.push_back(kv.first + "=" + kv.second);
        }
    }
    (void)all_done;
    return write_lines(path, out);
}

} /* namespace */

std::string zm_trim(const std::string &text)
{
    size_t start = 0;
    while (start < text.size() &&
           std::isspace(static_cast<unsigned char>(text[start]))) {
        ++start;
    }
    size_t end = text.size();
    while (end > start &&
           std::isspace(static_cast<unsigned char>(text[end - 1]))) {
        --end;
    }
    return text.substr(start, end - start);
}

void ZMConfig::set_defaults()
{
    for (int i = 0; i < ZM_ACTION_COUNT; ++i) {
        const char *def = zm_hotkey_default_key((ZmActionId)i);
        hotkeys[i] = def != nullptr ? def : "";
    }
    overlay_scale = 1.0;
    overlay_opacity = 0.82;
    show_fps = false;
    theme = "reddot";
    console_enabled = true;
    guide_enabled = false;
    guide_title.clear();
    guide_text.clear();
    guide_status = false;
    guide_autoshot_ms = 0;

    aimbot_enabled = false;
    aimbot_ads_only = true;
    aimbot_head = true;
    aimbot_fov = 20.0;
    aimbot_max_distance = 800.0;
    aimbot_smoothing = 0.35;
    aimbot_target_mode = 0;
    aimbot_lead_ms = 0.0;
    aimbot_jitter = 0.0;
    triggerbot_enabled = false;
    triggerbot_delay_ms = 60;
    triggerbot_chance = 100;
    triggerbot_burst = 1;
    triggerbot_burst_gap_ms = 90;

    esp_enabled = false;
    esp_boxes = true;
    esp_health = true;
    esp_distance = true;
    esp_snaplines = false;
    esp_max_distance = 1500.0;
    esp_health_bars = true;
    esp_names = true;
    esp_radar = false;
    esp_crosshair = false;
    esp_fov_circle = true;
    esp_fullbright = false;
    esp_nofog = false;
    chams_enabled = false;
    chams_color = 0;
    chams_through_walls = true;

    player_speed_mult = 1.0;
    player_no_fall_damage = false;
    player_infinite_sprint = false;
    player_melee_mult = 1.0;
    player_no_recoil = false;
    player_no_sway = false;
    player_super_jump = false;
    player_jump_mult = 2.0;
    player_melee_width_mult = 1.0;
    player_sprint_speed_scale = 1.5;
    player_back_speed_scale = 0.7;
    player_strafe_speed_scale = 0.8;

    camera_fov = 65.0;
    camera_third_person = false;
    camera_third_person_range = 120.0;

    unlimited_ammo = false;
    magazine_size = 420;
    shoot_through_walls = false;

    zombie_health_multiplier = 1.0;
    zombie_damage_multiplier = 1.0;
}

std::string config_default_path()
{
    wchar_t buffer[2048];
    DWORD len = GetEnvironmentVariableW(L"ZOMBIES_MANAGER_CONFIG", buffer,
                                        (DWORD)(sizeof(buffer) / sizeof(buffer[0])));
    if (len > 0 && len < sizeof(buffer) / sizeof(buffer[0])) {
        char narrow[4096];
        int n = WideCharToMultiByte(CP_UTF8, 0, buffer, (int)len, narrow,
                                    (int)sizeof(narrow), nullptr, nullptr);
        if (n > 0) {
            return std::string(narrow, (size_t)n);
        }
    }
    len = GetEnvironmentVariableW(L"APPDATA", buffer,
                                  (DWORD)(sizeof(buffer) / sizeof(buffer[0])));
    if (len > 0 && len < sizeof(buffer) / sizeof(buffer[0])) {
        char narrow[4096];
        int n = WideCharToMultiByte(CP_UTF8, 0, buffer, (int)len, narrow,
                                    (int)sizeof(narrow), nullptr, nullptr);
        if (n > 0) {
            return std::string(narrow, (size_t)n) +
                   "\\blackops-zombies-manager\\config.ini";
        }
    }
    return "config.ini";
}

bool config_load(ZMConfig &cfg)
{
    cfg.set_defaults();
    if (cfg.path.empty()) {
        cfg.path = config_default_path();
    }
    bool existed = false;
    std::vector<std::string> lines = read_lines(cfg.path, existed);
    if (!existed) {
        return false;
    }

    std::string section;
    for (const std::string &raw : lines) {
        std::string line = zm_trim(raw);
        if (line.empty() || line[0] == '#' || line[0] == ';') {
            continue;
        }
        if (line.front() == '[') {
            size_t close = line.find(']');
            if (close != std::string::npos) {
                section = lower_copy(zm_trim(line.substr(1, close - 1)));
            }
            continue;
        }
        size_t eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        std::string key = zm_trim(line.substr(0, eq));
        std::string value = zm_trim(line.substr(eq + 1));
        strip_quotes(value);

        if (section == "hotkeys") {
            for (int i = 0; i < ZM_HOTKEY_DEFAULT_COUNT; ++i) {
                if (iequals(key, ZM_HOTKEY_DEFAULTS[i].config_key)) {
                    /* Migrate the v0.1.0 default toggle_menu=Insert to "+". */
                    if (cfg.hotkeys[ZM_HOTKEY_DEFAULTS[i].id] == "Insert" &&
                        ZM_HOTKEY_DEFAULTS[i].id == ZM_ACTION_TOGGLE_MENU &&
                        value == "Insert") {
                        value = "+";
                    }
                    if (!value.empty()) {
                        cfg.hotkeys[ZM_HOTKEY_DEFAULTS[i].id] = value;
                    }
                    break;
                }
            }
        } else if (section == "general") {
            if (iequals(key, "theme")) {
                cfg.theme = value;
            } else if (iequals(key, "enable_console")) {
                cfg.console_enabled = parse_bool(value, cfg.console_enabled);
            }
        } else if (section == "guide") {
            if (iequals(key, "guide_enabled")) {
                cfg.guide_enabled = parse_bool(value, cfg.guide_enabled);
            } else if (iequals(key, "guide_title")) {
                cfg.guide_title = value;
            } else if (iequals(key, "guide_text")) {
                cfg.guide_text = value;
            } else if (iequals(key, "guide_status")) {
                cfg.guide_status = parse_bool(value, cfg.guide_status);
            } else if (iequals(key, "guide_autoshot_ms")) {
                int v = std::atoi(value.c_str());
                if (v < 0) v = 0;
                if (v > 10000) v = 10000;
                cfg.guide_autoshot_ms = v;
            }
        } else if (section == "overlay") {
            if (iequals(key, "overlay_scale")) {
                double v = std::atof(value.c_str());
                if (v < 0.75) v = 0.75;
                if (v > 1.75) v = 1.75;
                cfg.overlay_scale = v;
            } else if (iequals(key, "overlay_opacity")) {
                double v = std::atof(value.c_str());
                if (v < 0.50) v = 0.50;
                if (v > 1.00) v = 1.00;
                cfg.overlay_opacity = v;
            } else if (iequals(key, "show_fps")) {
                cfg.show_fps = parse_bool(value, cfg.show_fps);
            }
        } else if (section == "aimbot") {
            auto clampd = [](double v, double lo, double hi) {
                return v < lo ? lo : (v > hi ? hi : v);
            };
            if (iequals(key, "aimbot_enabled")) {
                cfg.aimbot_enabled = parse_bool(value, cfg.aimbot_enabled);
            } else if (iequals(key, "aimbot_ads_only")) {
                cfg.aimbot_ads_only = parse_bool(value, cfg.aimbot_ads_only);
            } else if (iequals(key, "aimbot_headshot")) {
                cfg.aimbot_head = parse_bool(value, cfg.aimbot_head);
            } else if (iequals(key, "aimbot_fov")) {
                cfg.aimbot_fov = clampd(std::atof(value.c_str()), 2.0, 90.0);
            } else if (iequals(key, "aimbot_max_distance")) {
                cfg.aimbot_max_distance = clampd(std::atof(value.c_str()), 50.0, 3000.0);
            } else if (iequals(key, "aimbot_smoothing")) {
                cfg.aimbot_smoothing = clampd(std::atof(value.c_str()), 0.02, 1.0);
            } else if (iequals(key, "aimbot_target_mode")) {
                int v = std::atoi(value.c_str());
                if (v < 0) v = 0;
                if (v > 2) v = 2;
                cfg.aimbot_target_mode = v;
            } else if (iequals(key, "aimbot_lead_ms")) {
                cfg.aimbot_lead_ms = clampd(std::atof(value.c_str()), 0.0, 250.0);
            } else if (iequals(key, "aimbot_jitter")) {
                cfg.aimbot_jitter = clampd(std::atof(value.c_str()), 0.0, 5.0);
            } else if (iequals(key, "triggerbot_enabled")) {
                cfg.triggerbot_enabled = parse_bool(value, cfg.triggerbot_enabled);
            } else if (iequals(key, "triggerbot_delay_ms")) {
                int v = std::atoi(value.c_str());
                if (v < 0) v = 0;
                if (v > 300) v = 300;
                cfg.triggerbot_delay_ms = v;
            } else if (iequals(key, "triggerbot_chance")) {
                int v = std::atoi(value.c_str());
                if (v < 1) v = 1;
                if (v > 100) v = 100;
                cfg.triggerbot_chance = v;
            } else if (iequals(key, "triggerbot_burst")) {
                int v = std::atoi(value.c_str());
                if (v < 1) v = 1;
                if (v > 10) v = 10;
                cfg.triggerbot_burst = v;
            } else if (iequals(key, "triggerbot_burst_gap_ms")) {
                int v = std::atoi(value.c_str());
                if (v < 40) v = 40;
                if (v > 500) v = 500;
                cfg.triggerbot_burst_gap_ms = v;
            }
        } else if (section == "esp") {
            auto clampd = [](double v, double lo, double hi) {
                return v < lo ? lo : (v > hi ? hi : v);
            };
            if (iequals(key, "esp_enabled")) {
                cfg.esp_enabled = parse_bool(value, cfg.esp_enabled);
            } else if (iequals(key, "esp_boxes")) {
                cfg.esp_boxes = parse_bool(value, cfg.esp_boxes);
            } else if (iequals(key, "esp_health")) {
                cfg.esp_health = parse_bool(value, cfg.esp_health);
            } else if (iequals(key, "esp_distance")) {
                cfg.esp_distance = parse_bool(value, cfg.esp_distance);
            } else if (iequals(key, "esp_snaplines")) {
                cfg.esp_snaplines = parse_bool(value, cfg.esp_snaplines);
            } else if (iequals(key, "esp_max_distance")) {
                cfg.esp_max_distance = clampd(std::atof(value.c_str()), 100.0, 4000.0);
            } else if (iequals(key, "esp_health_bars")) {
                cfg.esp_health_bars = parse_bool(value, cfg.esp_health_bars);
            } else if (iequals(key, "esp_names")) {
                cfg.esp_names = parse_bool(value, cfg.esp_names);
            } else if (iequals(key, "esp_radar")) {
                cfg.esp_radar = parse_bool(value, cfg.esp_radar);
            } else if (iequals(key, "esp_crosshair")) {
                cfg.esp_crosshair = parse_bool(value, cfg.esp_crosshair);
            } else if (iequals(key, "esp_fov_circle")) {
                cfg.esp_fov_circle = parse_bool(value, cfg.esp_fov_circle);
            } else if (iequals(key, "esp_fullbright")) {
                cfg.esp_fullbright = parse_bool(value, cfg.esp_fullbright);
            } else if (iequals(key, "esp_nofog")) {
                cfg.esp_nofog = parse_bool(value, cfg.esp_nofog);
            }
        } else if (section == "player") {
            if (iequals(key, "player_speed_mult")) {
                double v = std::atof(value.c_str());
                if (v < 1.0) v = 1.0;
                if (v > 3.0) v = 3.0;
                cfg.player_speed_mult = v;
            } else if (iequals(key, "player_no_fall_damage")) {
                cfg.player_no_fall_damage = parse_bool(value, cfg.player_no_fall_damage);
            } else if (iequals(key, "player_infinite_sprint")) {
                cfg.player_infinite_sprint = parse_bool(value, cfg.player_infinite_sprint);
            } else if (iequals(key, "player_melee_mult")) {
                double v = std::atof(value.c_str());
                if (v < 1.0) v = 1.0;
                if (v > 5.0) v = 5.0;
                cfg.player_melee_mult = v;
            } else if (iequals(key, "player_no_recoil")) {
                cfg.player_no_recoil = parse_bool(value, cfg.player_no_recoil);
            } else if (iequals(key, "player_no_sway")) {
                cfg.player_no_sway = parse_bool(value, cfg.player_no_sway);
            } else if (iequals(key, "player_super_jump")) {
                cfg.player_super_jump = parse_bool(value, cfg.player_super_jump);
            } else if (iequals(key, "player_jump_mult")) {
                double v = std::atof(value.c_str());
                if (v < 1.0) v = 1.0;
                if (v > 4.0) v = 4.0;
                cfg.player_jump_mult = v;
            } else if (iequals(key, "player_melee_width_mult")) {
                double v = std::atof(value.c_str());
                if (v < 1.0) v = 1.0;
                if (v > 5.0) v = 5.0;
                cfg.player_melee_width_mult = v;
            } else if (iequals(key, "player_sprint_speed_scale")) {
                double v = std::atof(value.c_str());
                if (v < 1.0) v = 1.0;
                if (v > 3.0) v = 3.0;
                cfg.player_sprint_speed_scale = v;
            } else if (iequals(key, "player_back_speed_scale")) {
                double v = std::atof(value.c_str());
                if (v < 0.5) v = 0.5;
                if (v > 1.5) v = 1.5;
                cfg.player_back_speed_scale = v;
            } else if (iequals(key, "player_strafe_speed_scale")) {
                double v = std::atof(value.c_str());
                if (v < 0.5) v = 0.5;
                if (v > 1.5) v = 1.5;
                cfg.player_strafe_speed_scale = v;
            }
        } else if (section == "chams") {
            if (iequals(key, "chams_enabled")) {
                cfg.chams_enabled = parse_bool(value, cfg.chams_enabled);
            } else if (iequals(key, "chams_color")) {
                int v = std::atoi(value.c_str());
                if (v < 0) v = 0;
                if (v > 7) v = 7;
                cfg.chams_color = v;
            } else if (iequals(key, "chams_through_walls")) {
                cfg.chams_through_walls = parse_bool(value, cfg.chams_through_walls);
            }
        } else if (section == "camera") {
            if (iequals(key, "camera_fov")) {
                double v = std::atof(value.c_str());
                if (v < 55.0) v = 55.0;
                if (v > 120.0) v = 120.0;
                cfg.camera_fov = v;
            } else if (iequals(key, "camera_third_person")) {
                cfg.camera_third_person = parse_bool(value, cfg.camera_third_person);
            } else if (iequals(key, "camera_third_person_range")) {
                double v = std::atof(value.c_str());
                if (v < 60.0) v = 60.0;
                if (v > 300.0) v = 300.0;
                cfg.camera_third_person_range = v;
            }
        } else if (section == "weapons") {
            if (iequals(key, "unlimited_ammo")) {
                cfg.unlimited_ammo = parse_bool(value, cfg.unlimited_ammo);
            } else if (iequals(key, "magazine_size")) {
                int v = std::atoi(value.c_str());
                if (v < 20) v = 20;
                if (v > 999) v = 999;
                cfg.magazine_size = v;
            } else if (iequals(key, "shoot_through_walls")) {
                cfg.shoot_through_walls = parse_bool(value, cfg.shoot_through_walls);
            }
        } else if (section == "zombies") {
            auto clampd = [](double v, double lo, double hi) {
                return v < lo ? lo : (v > hi ? hi : v);
            };
            if (iequals(key, "zombie_health_multiplier")) {
                cfg.zombie_health_multiplier =
                    clampd(std::atof(value.c_str()), 1.0, 10.0);
            } else if (iequals(key, "zombie_damage_multiplier")) {
                cfg.zombie_damage_multiplier =
                    clampd(std::atof(value.c_str()), 1.0, 100.0);
            }
        }
    }
    return true;
}

bool config_save_hotkeys(const ZMConfig &cfg)
{
    std::vector<std::pair<std::string, std::string>> updates;
    for (int i = 0; i < ZM_HOTKEY_DEFAULT_COUNT; ++i) {
        const ZmHotkeyDefault &def = ZM_HOTKEY_DEFAULTS[i];
        updates.emplace_back(def.config_key, cfg.hotkeys[def.id]);
    }
    return update_ini(cfg.path, "hotkeys", updates);
}

bool config_save_overlay(const ZMConfig &cfg)
{
    bool ok = update_ini(cfg.path, "general",
                         { { "theme", cfg.theme } });
    char scale[32];
    char opacity[32];
    snprintf(scale, sizeof(scale), "%.2f", cfg.overlay_scale);
    snprintf(opacity, sizeof(opacity), "%.2f", cfg.overlay_opacity);
    ok = update_ini(cfg.path, "overlay",
                    { { "overlay_scale", scale },
                      { "overlay_opacity", opacity },
                      { "show_fps", cfg.show_fps ? "1" : "0" } }) && ok;
    return ok;
}

bool config_save_vision(const ZMConfig &cfg)
{
    char fov[32];
    char aim_dist[32];
    char smooth[32];
    char esp_dist[32];
    snprintf(fov, sizeof(fov), "%.1f", cfg.aimbot_fov);
    snprintf(aim_dist, sizeof(aim_dist), "%.0f", cfg.aimbot_max_distance);
    snprintf(smooth, sizeof(smooth), "%.2f", cfg.aimbot_smoothing);
    char lead[32];
    char jitter[32];
    char trg_delay[16];
    char trg_chance[16];
    char trg_mode[16];
    char trg_burst[16];
    char trg_gap[16];
    snprintf(lead, sizeof(lead), "%.0f", cfg.aimbot_lead_ms);
    snprintf(jitter, sizeof(jitter), "%.2f", cfg.aimbot_jitter);
    snprintf(trg_delay, sizeof(trg_delay), "%d", cfg.triggerbot_delay_ms);
    snprintf(trg_chance, sizeof(trg_chance), "%d", cfg.triggerbot_chance);
    snprintf(trg_mode, sizeof(trg_mode), "%d", cfg.aimbot_target_mode);
    snprintf(trg_burst, sizeof(trg_burst), "%d", cfg.triggerbot_burst);
    snprintf(trg_gap, sizeof(trg_gap), "%d", cfg.triggerbot_burst_gap_ms);
    snprintf(esp_dist, sizeof(esp_dist), "%.0f", cfg.esp_max_distance);
    bool ok = update_ini(cfg.path, "aimbot",
                         { { "aimbot_enabled", cfg.aimbot_enabled ? "1" : "0" },
                           { "aimbot_ads_only", cfg.aimbot_ads_only ? "1" : "0" },
                           { "aimbot_headshot", cfg.aimbot_head ? "1" : "0" },
                           { "aimbot_fov", fov },
                           { "aimbot_max_distance", aim_dist },
                           { "aimbot_smoothing", smooth },
                           { "aimbot_target_mode", trg_mode },
                           { "aimbot_lead_ms", lead },
                           { "aimbot_jitter", jitter },
                           { "triggerbot_enabled", cfg.triggerbot_enabled ? "1" : "0" },
                           { "triggerbot_delay_ms", trg_delay },
                           { "triggerbot_chance", trg_chance },
                           { "triggerbot_burst", trg_burst },
                           { "triggerbot_burst_gap_ms", trg_gap } });
    ok = update_ini(cfg.path, "esp",
                    { { "esp_enabled", cfg.esp_enabled ? "1" : "0" },
                      { "esp_boxes", cfg.esp_boxes ? "1" : "0" },
                      { "esp_health", cfg.esp_health ? "1" : "0" },
                      { "esp_distance", cfg.esp_distance ? "1" : "0" },
                      { "esp_snaplines", cfg.esp_snaplines ? "1" : "0" },
                      { "esp_max_distance", esp_dist },
                      { "esp_health_bars", cfg.esp_health_bars ? "1" : "0" },
                      { "esp_names", cfg.esp_names ? "1" : "0" },
                      { "esp_radar", cfg.esp_radar ? "1" : "0" },
                      { "esp_crosshair", cfg.esp_crosshair ? "1" : "0" },
                      { "esp_fov_circle", cfg.esp_fov_circle ? "1" : "0" },
                      { "esp_fullbright", cfg.esp_fullbright ? "1" : "0" },
                      { "esp_nofog", cfg.esp_nofog ? "1" : "0" } }) && ok;
    return ok;
}

bool config_save_player(const ZMConfig &cfg)
{
    char speed[32];
    char melee[32];
    char jump[32];
    char width[32];
    char sprint[32];
    char back[32];
    char strafe[32];
    snprintf(speed, sizeof(speed), "%.2f", cfg.player_speed_mult);
    snprintf(melee, sizeof(melee), "%.2f", cfg.player_melee_mult);
    snprintf(jump, sizeof(jump), "%.2f", cfg.player_jump_mult);
    snprintf(width, sizeof(width), "%.2f", cfg.player_melee_width_mult);
    snprintf(sprint, sizeof(sprint), "%.2f", cfg.player_sprint_speed_scale);
    snprintf(back, sizeof(back), "%.2f", cfg.player_back_speed_scale);
    snprintf(strafe, sizeof(strafe), "%.2f", cfg.player_strafe_speed_scale);
    return update_ini(cfg.path, "player",
                      { { "player_speed_mult", speed },
                        { "player_no_fall_damage", cfg.player_no_fall_damage ? "1" : "0" },
                        { "player_infinite_sprint", cfg.player_infinite_sprint ? "1" : "0" },
                        { "player_melee_mult", melee },
                        { "player_no_recoil", cfg.player_no_recoil ? "1" : "0" },
                        { "player_no_sway", cfg.player_no_sway ? "1" : "0" },
                        { "player_super_jump", cfg.player_super_jump ? "1" : "0" },
                        { "player_jump_mult", jump },
                        { "player_melee_width_mult", width },
                        { "player_sprint_speed_scale", sprint },
                        { "player_back_speed_scale", back },
                        { "player_strafe_speed_scale", strafe } });
}

bool config_save_camera(const ZMConfig &cfg)
{
    char fov[32];
    char range[32];
    snprintf(fov, sizeof(fov), "%.0f", cfg.camera_fov);
    snprintf(range, sizeof(range), "%.0f", cfg.camera_third_person_range);
    return update_ini(cfg.path, "camera",
                      { { "camera_fov", fov },
                        { "camera_third_person", cfg.camera_third_person ? "1" : "0" },
                        { "camera_third_person_range", range } });
}

bool config_save_weapons(const ZMConfig &cfg)
{
    char mag[16];
    snprintf(mag, sizeof(mag), "%d", cfg.magazine_size);
    return update_ini(cfg.path, "weapons",
                      { { "unlimited_ammo", cfg.unlimited_ammo ? "1" : "0" },
                        { "magazine_size", mag },
                        { "shoot_through_walls", cfg.shoot_through_walls ? "1" : "0" } });
}

bool config_save_chams(const ZMConfig &cfg)
{
    char color[16];
    snprintf(color, sizeof(color), "%d", cfg.chams_color);
    return update_ini(cfg.path, "chams",
                      { { "chams_enabled", cfg.chams_enabled ? "1" : "0" },
                        { "chams_color", color },
                        { "chams_through_walls", cfg.chams_through_walls ? "1" : "0" } });
}

bool config_save_zombies(const ZMConfig &cfg)
{
    char hp[32];
    char dmg[32];
    snprintf(hp, sizeof(hp), "%.2f", cfg.zombie_health_multiplier);
    snprintf(dmg, sizeof(dmg), "%.2f", cfg.zombie_damage_multiplier);
    return update_ini(cfg.path, "zombies",
                      { { "zombie_health_multiplier", hp },
                        { "zombie_damage_multiplier", dmg } });
}
