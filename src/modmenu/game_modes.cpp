/*
 * game_modes.cpp - Data-driven game mode definitions (built-ins + mode.ini).
 */
#include "game_modes.hpp"

#include "log.hpp"

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

std::vector<GameModeInfo> g_modes;
std::string g_modes_dir; /* Windows-style directory of the user modes */

/* Gun Game ladder: one weapon per kill, ending with the Ray Gun. */
const char *const kGunGameLadder[] = {
    "rottweil72_zm", /* Olympia */
    "mp5k_zm",       /* MP5K */
    "ak74u_zm",      /* AK-74u */
    "ithaca_zm",     /* Stakeout */
    "m16_zm",        /* M16 */
    "galil_zm",      /* Galil */
    "commando_zm",   /* Commando */
    "spas_zm",       /* SPAS-12 */
    "ray_gun_zm",    /* Ray Gun */
};

std::string trim(const std::string &s)
{
    size_t a = 0;
    size_t b = s.size();
    while (a < b && std::isspace((unsigned char)s[a])) {
        ++a;
    }
    while (b > a && std::isspace((unsigned char)s[b - 1])) {
        --b;
    }
    return s.substr(a, b - a);
}

std::string lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });
    return s;
}

std::vector<std::string> split_commas(const std::string &v)
{
    std::vector<std::string> out;
    size_t start = 0;
    while (start <= v.size()) {
        const size_t comma = v.find(',', start);
        std::string item = trim(v.substr(start, comma == std::string::npos ? std::string::npos
                                                                            : comma - start));
        if (!item.empty()) {
            out.push_back(item);
        }
        if (comma == std::string::npos) {
            break;
        }
        start = comma + 1;
    }
    return out;
}

void add_builtin_standard()
{
    GameModeInfo m;
    m.id = "standard";
    m.name = "Standard Survival";
    m.description = "The original Black Ops Zombies experience, untouched.";
    m.source = "built-in";
    g_modes.push_back(m);
}

void add_builtin_one_shot()
{
    GameModeInfo m;
    m.id = "one_shot";
    m.name = "One Shot";
    m.description = "Every bullet is lethal: player damage x100. One hit drops any zombie.";
    m.source = "built-in";
    m.player_damage_mult = 100.0;
    g_modes.push_back(m);
}

void add_builtin_gun_game()
{
    GameModeInfo m;
    m.id = "gun_game";
    m.name = "Gun Game";
    m.description = "Each zombie kill hands you the next weapon in the ladder. Finish on the Ray Gun.";
    m.source = "built-in";
    m.kill_reward = "next_weapon";
    for (const char *id : kGunGameLadder) {
        m.kill_reward_list.push_back(id);
    }
    g_modes.push_back(m);
}

} /* namespace */

namespace game_modes {

bool parse_mode_file(const std::string &path, const std::string &id, GameModeInfo &out)
{
    FILE *f = std::fopen(path.c_str(), "rb");
    if (f == nullptr) {
        return false;
    }
    out = GameModeInfo();
    out.id = id;
    out.source = path;
    out.name = id;
    char line[1024];
    while (std::fgets(line, sizeof(line), f) != nullptr) {
        std::string s = trim(line);
        if (s.empty() || s[0] == '#' || s[0] == ';' || s[0] == '[') {
            continue;
        }
        const size_t eq = s.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        const std::string key = lower(trim(s.substr(0, eq)));
        std::string val = trim(s.substr(eq + 1));
        if (val.size() >= 2 && ((val.front() == '"' && val.back() == '"') ||
                                (val.front() == '\'' && val.back() == '\''))) {
            val = val.substr(1, val.size() - 2);
        }
        if (key == "name") {
            if (!val.empty()) {
                out.name = val;
            }
        } else if (key == "description") {
            out.description = val;
        } else if (key == "player_damage_mult") {
            const double d = std::atof(val.c_str());
            if (d > 0.01 && d <= 1000.0) {
                out.player_damage_mult = d;
            }
        } else if (key == "zombie_health_mult") {
            const double d = std::atof(val.c_str());
            if (d > 0.01 && d <= 100.0) {
                out.zombie_health_mult = d;
            }
        } else if (key == "hunger_interval_ms") {
            const int v = std::atoi(val.c_str());
            if (v >= 0 && v <= 600000) {
                out.hunger_interval_ms = v;
            }
        } else if (key == "hunger_damage") {
            const int v = std::atoi(val.c_str());
            if (v >= 0 && v <= 500) {
                out.hunger_damage = v;
            }
        } else if (key == "kill_heal") {
            const int v = std::atoi(val.c_str());
            if (v >= 0 && v <= 500) {
                out.kill_heal = v;
            }
        } else if (key == "kill_reward") {
            const std::string r = lower(val);
            if (r == "none" || r == "next_weapon" || r == "random_weapon") {
                out.kill_reward = r;
            }
        } else if (key == "kill_reward_list") {
            out.kill_reward_list = split_commas(val);
        }
    }
    std::fclose(f);
    return true;
}

void reload()
{
    g_modes.clear();
    add_builtin_standard();
    add_builtin_one_shot();
    add_builtin_gun_game();
    if (g_modes_dir.empty()) {
        return;
    }
    const std::string pattern = g_modes_dir + "\\*";
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) {
        return;
    }
    int loaded = 0;
    do {
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
            continue;
        }
        if (std::strcmp(fd.cFileName, ".") == 0 || std::strcmp(fd.cFileName, "..") == 0) {
            continue;
        }
        const std::string id = fd.cFileName;
        const std::string ini = g_modes_dir + "\\" + id + "\\mode.ini";
        GameModeInfo m;
        if (parse_mode_file(ini, id, m)) {
            g_modes.push_back(m);
            loaded++;
            ZM_LOG_INFO("Game modes: loaded '%s' (%s) from %s", m.name.c_str(), m.id.c_str(),
                        ini.c_str());
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    if (loaded > 0) {
        ZM_LOG_INFO("Game modes: %d user mode(s) loaded (%d total)", loaded, (int)g_modes.size());
    }
}

void init(const std::string &config_path)
{
    /* <config dir>/modes next to config.ini (works with Z:\... paths). */
    std::string dir = config_path;
    const size_t slash = dir.find_last_of("\\/");
    if (slash != std::string::npos) {
        dir = dir.substr(0, slash);
    } else {
        dir = ".";
    }
    std::replace(dir.begin(), dir.end(), '/', '\\');
    g_modes_dir = dir + "\\modes";
    reload();
    ZM_LOG_INFO("Game modes: %d available (user dir %s)", (int)g_modes.size(), g_modes_dir.c_str());
}

int count()
{
    return (int)g_modes.size();
}

const GameModeInfo &at(int index)
{
    if (g_modes.empty()) {
        static GameModeInfo empty;
        return empty;
    }
    if (index < 0) {
        index = 0;
    }
    if (index >= (int)g_modes.size()) {
        index = (int)g_modes.size() - 1;
    }
    return g_modes[index];
}

int index_of(const std::string &id)
{
    for (int i = 0; i < (int)g_modes.size(); ++i) {
        if (g_modes[i].id == id) {
            return i;
        }
    }
    return -1;
}

} /* namespace game_modes */
