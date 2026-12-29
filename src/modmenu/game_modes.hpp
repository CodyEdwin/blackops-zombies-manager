/*
 * game_modes.hpp - Data-driven game modes for the in-game BLACK OPS ZOMBIES
 * lobby (foundation of the unofficial modding suite).
 *
 * Modes are simple `mode.ini` files in
 *   <config dir>/modes/<folder>/mode.ini
 * (created by hand or with `zmtool init <name>`), plus a few built-ins:
 *   standard  - untouched Black Ops Zombies
 *   one_shot  - every bullet is lethal (player damage x100)
 *   gun_game  - each kill hands you the next weapon in the ladder
 *
 * Supported keys:
 *   name, description
 *   player_damage_mult   damage dealt by the player to zombies (x, default 1)
 *   zombie_health_mult   zombie health multiplier (x, default 1)
 *   hunger_interval_ms   survival: every N ms the player takes hunger damage
 *   hunger_damage        HP lost per hunger tick (default 8)
 *   kill_heal            HP restored per zombie kill
 *   kill_reward          none | next_weapon | random_weapon
 *   kill_reward_list     comma-separated BO1 weapon ids used by kill_reward
 */
#ifndef ZM_GAME_MODES_HPP
#define ZM_GAME_MODES_HPP

#include <string>
#include <vector>

struct GameModeInfo {
    std::string id;          /* folder name / built-in id */
    std::string name;        /* display name */
    std::string description; /* one or two lines for the lobby card */
    std::string source;      /* "built-in" or path of mode.ini */

    double player_damage_mult = 1.0; /* player -> zombie damage multiplier */
    double zombie_health_mult = 1.0; /* zombie health multiplier */
    int hunger_interval_ms = 0;      /* 0 = disabled */
    int hunger_damage = 8;
    int kill_heal = 0;
    std::string kill_reward = "none"; /* none | next_weapon | random_weapon */
    std::vector<std::string> kill_reward_list;
};

namespace game_modes {

/* Load built-in modes and scan <config dir>/modes for mode.ini files.
 * `config_path` is the manager config.ini path (its folder is the base). */
void init(const std::string &config_path);
/* Re-scan the modes directory (keeps built-ins). */
void reload();

int count();
const GameModeInfo &at(int index);
/* Index of the mode with this id, or -1. */
int index_of(const std::string &id);

/* Parse one mode.ini file into `out` (returns false on a missing/unreadable
 * file; missing keys keep their defaults). `id` is derived from the folder. */
bool parse_mode_file(const std::string &path, const std::string &id, GameModeInfo &out);

} /* namespace game_modes */

#endif /* ZM_GAME_MODES_HPP */
