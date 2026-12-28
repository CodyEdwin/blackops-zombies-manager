/*
 * cheats.cpp - Modular solo/offline cheat suite for the in-game mod menu.
 */
#include "cheats.hpp"

#include "log.hpp"

#include <cstdio>

namespace {

/* Curated list of BO1 Zombies weapon script ids used by the give console
 * command. These follow the `<name>_zm` convention (upgraded variants are
 * derived as `<name>_upgraded_zm`). The Weapons tab also exposes a custom id
 * field so a player can try any build-specific script name. */
const WeaponOption kWeapons[] = {
    { "M1911",              "m1911_zm" },
    { "Python",             "python_zm" },
    { "CZ75",               "cz75_zm" },
    { "C96",                "c96_zm" },
    { "Olympia",            "olympia_zm" },
    { "M14",                "m14_zm" },
    { "MP5K",               "mp5k_zm" },
    { "AK-74u",             "ak74u_zm" },
    { "Stakeout",           "stakeout_zm" },
    { "M16",                "m16_zm" },
    { "Thompson",           "thompson_zm" },
    { "Type 100",           "type100_zm" },
    { "Trench Gun",         "trench_zm" },
    { "MP40",               "mp40_zm" },
    { "BAR",                "bar_zm" },
    { "MG42",               "mg42_zm" },
    { "Galil",              "galil_zm" },
    { "AUG",                "aug_zm" },
    { "Commando",           "commando_zm" },
    { "FAMAS",              "famas_zm" },
    { "HK21",               "hk21_zm" },
    { "SPAS-12",            "spas_zm" },
    { "Dragunov",           "dragunov_zm" },
    { "WA2000",             "wa2000_zm" },
    { "L96A1",              "l96a1_zm" },
    { "HS10",               "hs10_zm" },
    { "Ray Gun",            "ray_gun_zm" },
    { "Thundergun",         "thundergun_zm" },
    { "Freeze Gun",         "freeze_gun_zm" },
    { "Zombie Gun",         "zombie_gun_zm" },
    { "Crossbow",           "crossbow_zm" },
    { "RPG",                "rpg_zm" },
    { "China Lake",         "china_lake_zm" },
    { "M72 LAW",            "m72_law_zm" },
    { "Strela-3",           "strela_zm" },
    { "Ballistic Knife",    "knife_ballistic_zm" },
    { "Bowie Knife",        "knife_ballistic_bowie_zm" }
};

const char *const kPerks[] = {
    "Juggernog",
    "Speed Cola",
    "Quick Revive",
    "Double Tap Root Beer",
    "Stamin-Up",
    "PhD Flopper",
    "Mule Kick",
    "Deadshot Daiquiri"
};

/* Derive the Pack-a-Punch variant id following the game's naming convention
 * observed in executable strings: knife_ballistic_upgraded_zm. */
std::string upgraded_id(const std::string &id)
{
    if (id.size() > 3 && id.compare(id.size() - 3, 3, "_zm") == 0) {
        return id.substr(0, id.size() - 3) + "_upgraded_zm";
    }
    return id + "_upgraded";
}

} /* namespace */

Cheats::Cheats(GameBridge *bridge) : bridge_(bridge)
{
    for (int i = 0; i < 8; ++i) {
        perk_active[i] = false;
    }
    for (int i = 0; i < 3; ++i) {
        teleport_saved[i] = false;
        for (int j = 0; j < 3; ++j) {
            teleport_pos[i][j] = 0.0f;
        }
    }
}

const WeaponOption *Cheats::weapons(int &count)
{
    count = (int)(sizeof(kWeapons) / sizeof(kWeapons[0]));
    return kWeapons;
}

int Cheats::perk_count()
{
    return (int)(sizeof(kPerks) / sizeof(kPerks[0]));
}

const char *Cheats::perk_name(int index)
{
    if (index < 0 || index >= perk_count()) {
        return "";
    }
    return kPerks[index];
}

ActionResult Cheats::unavailable(const char *feature) const
{
    char msg[256];
    snprintf(msg, sizeof(msg),
             "%s unavailable: no verified offset/profile for this BlackOps.exe build "
             "(see docs/offset-research.md)",
             feature);
    return { false, msg };
}

bool Cheats::points_supported() const
{
    return bridge_ != nullptr && bridge_->points_available();
}

bool Cheats::round_supported() const
{
    return bridge_ != nullptr && bridge_->round_available();
}

bool Cheats::position_supported() const
{
    return bridge_ != nullptr && bridge_->position_available();
}

bool Cheats::console_supported() const
{
    return bridge_ != nullptr && bridge_->console_available();
}

/* ------------------------------------------------------------------------- */
/* Console-backed actions                                                    */
/* ------------------------------------------------------------------------- */

ActionResult Cheats::toggle_god()
{
    if (bridge_ == nullptr) {
        return { false, "Game bridge not initialised" };
    }
    ActionResult r = bridge_->execute_console("god");
    if (r.ok) {
        god_on = !god_on;
        r.message = god_on ? "God mode ON (console: god)" : "God mode OFF (console: god)";
    }
    return r;
}

ActionResult Cheats::toggle_noclip()
{
    if (bridge_ == nullptr) {
        return { false, "Game bridge not initialised" };
    }
    ActionResult r = bridge_->execute_console("noclip");
    if (r.ok) {
        noclip_on = !noclip_on;
        r.message = noclip_on ? "Noclip ON (console: noclip)" : "Noclip OFF (console: noclip)";
    }
    return r;
}

ActionResult Cheats::max_ammo()
{
    if (bridge_ == nullptr) {
        return { false, "Game bridge not initialised" };
    }
    return bridge_->execute_console("give ammo");
}

ActionResult Cheats::quick_restart()
{
    if (bridge_ == nullptr) {
        return { false, "Game bridge not initialised" };
    }
    return bridge_->execute_console("fast_restart");
}

ActionResult Cheats::console_command(const std::string &command)
{
    if (bridge_ == nullptr) {
        return { false, "Game bridge not initialised" };
    }
    return bridge_->execute_console(command);
}

/* ------------------------------------------------------------------------- */
/* Memory-backed actions                                                     */
/* ------------------------------------------------------------------------- */

ActionResult Cheats::read_points(int &out) const
{
    if (bridge_ == nullptr) {
        return { false, "Game bridge not initialised" };
    }
    if (!bridge_->points_available()) {
        return unavailable("Points");
    }
    if (!bridge_->read_points(out)) {
        return { false, "Could not resolve the points field (stale pointer; stay in a match)" };
    }
    return { true, "Points read" };
}

ActionResult Cheats::add_points(int delta)
{
    if (bridge_ == nullptr) {
        return { false, "Game bridge not initialised" };
    }
    if (!bridge_->points_available()) {
        return unavailable("Add points");
    }
    int current = 0;
    if (!bridge_->read_points(current)) {
        return { false, "Could not resolve the points field (stale pointer; stay in a match)" };
    }
    int updated = current + delta;
    if (updated < 0) updated = 0;
    if (!bridge_->write_points(updated)) {
        return { false, "Failed to write points" };
    }
    char msg[96];
    snprintf(msg, sizeof(msg), "Points: %d -> %d", current, updated);
    return { true, msg };
}

ActionResult Cheats::set_points(int value)
{
    if (bridge_ == nullptr) {
        return { false, "Game bridge not initialised" };
    }
    if (!bridge_->points_available()) {
        return unavailable("Set points");
    }
    if (value < 0) {
        value = 0;
    }
    if (!bridge_->write_points(value)) {
        return { false, "Failed to write points" };
    }
    char msg[96];
    snprintf(msg, sizeof(msg), "Points set to %d", value);
    return { true, msg };
}

ActionResult Cheats::read_round(int &out) const
{
    if (bridge_ == nullptr) {
        return { false, "Game bridge not initialised" };
    }
    if (!bridge_->round_available()) {
        return unavailable("Round");
    }
    if (!bridge_->read_round(out)) {
        return { false, "Could not resolve the round counter" };
    }
    return { true, "Round read" };
}

ActionResult Cheats::next_round()
{
    if (bridge_ == nullptr) {
        return { false, "Game bridge not initialised" };
    }
    if (!bridge_->round_available()) {
        return unavailable("Next round");
    }
    int current = 0;
    if (!bridge_->read_round(current)) {
        return { false, "Could not resolve the round counter" };
    }
    if (!bridge_->write_round(current + 1)) {
        return { false, "Failed to write the round counter" };
    }
    char msg[96];
    snprintf(msg, sizeof(msg), "Round: %d -> %d", current, current + 1);
    return { true, msg };
}

ActionResult Cheats::set_round(int value)
{
    if (bridge_ == nullptr) {
        return { false, "Game bridge not initialised" };
    }
    if (!bridge_->round_available()) {
        return unavailable("Set round");
    }
    if (value < 1) {
        value = 1;
    }
    if (!bridge_->write_round(value)) {
        return { false, "Failed to write the round counter" };
    }
    char msg[96];
    snprintf(msg, sizeof(msg), "Round set to %d", value);
    return { true, msg };
}

ActionResult Cheats::give_weapon(const std::string &weapon_id, bool upgraded)
{
    if (bridge_ == nullptr) {
        return { false, "Game bridge not initialised" };
    }
    std::string id = weapon_id;
    if (id.empty()) {
        return { false, "No weapon id selected" };
    }
    if (upgraded) {
        id = upgraded_id(id);
    }
    return bridge_->execute_console("give " + id);
}

ActionResult Cheats::all_perks()
{
    if (bridge_ == nullptr) {
        return { false, "Game bridge not initialised" };
    }
    /* Perk state lives in engine structures rather than a stable console
     * command; enable once verified offsets are added to signatures.hpp. */
    return { false, "All perks unavailable: no verified perk state path for this build "
                    "(use the console quick command if you know a working command)" };
}

ActionResult Cheats::grant_perk(const char *name)
{
    if (bridge_ == nullptr) {
        return { false, "Game bridge not initialised" };
    }
    (void)name;
    return { false, "Individual perks unavailable: no verified perk state path for this build" };
}

ActionResult Cheats::kill_zombies()
{
    if (bridge_ == nullptr) {
        return { false, "Game bridge not initialised" };
    }
    return { false, "Kill all zombies unavailable: no verified entity list offset for this build" };
}

ActionResult Cheats::toggle_freeze_zombies()
{
    if (bridge_ == nullptr) {
        return { false, "Game bridge not initialised" };
    }
    return { false, "Freeze zombies unavailable: no verified entity/AI flag for this build" };
}

ActionResult Cheats::save_position(int slot)
{
    if (bridge_ == nullptr) {
        return { false, "Game bridge not initialised" };
    }
    if (slot < 0 || slot >= 3) {
        return { false, "Invalid teleport slot" };
    }
    if (!bridge_->position_available()) {
        return unavailable("Save position");
    }
    float pos[3] = {};
    if (!bridge_->read_position(pos)) {
        return { false, "Could not resolve local player position" };
    }
    for (int i = 0; i < 3; ++i) {
        teleport_pos[slot][i] = pos[i];
    }
    teleport_saved[slot] = true;
    char msg[128];
    snprintf(msg, sizeof(msg), "Saved slot %d: %.1f, %.1f, %.1f",
             slot + 1, pos[0], pos[1], pos[2]);
    return { true, msg };
}

ActionResult Cheats::teleport_to_slot(int slot)
{
    if (bridge_ == nullptr) {
        return { false, "Game bridge not initialised" };
    }
    if (slot < 0 || slot >= 3) {
        return { false, "Invalid teleport slot" };
    }
    if (!teleport_saved[slot]) {
        return { false, "Teleport slot is empty; save a position first" };
    }
    if (!bridge_->position_available()) {
        return unavailable("Teleport");
    }
    if (!bridge_->write_position(teleport_pos[slot])) {
        return { false, "Failed to write local player position" };
    }
    char msg[96];
    snprintf(msg, sizeof(msg), "Teleported to slot %d", slot + 1);
    return { true, msg };
}

/* ------------------------------------------------------------------------- */
/* Hotkey dispatcher                                                         */
/* ------------------------------------------------------------------------- */

ActionResult Cheats::execute_hotkey(ZmActionId id)
{
    switch (id) {
    case ZM_ACTION_GOD_MODE:
        return toggle_god();
    case ZM_ACTION_NOCLIP:
        return toggle_noclip();
    case ZM_ACTION_ADD_POINTS:
        return add_points(1000);
    case ZM_ACTION_MAX_AMMO:
        return max_ammo();
    case ZM_ACTION_GIVE_UPGRADED: {
        int count = 0;
        const WeaponOption *list = weapons(count);
        if (selected_weapon < 0 || selected_weapon >= count) {
            return { false, "No weapon selected" };
        }
        return give_weapon(list[selected_weapon].id, true);
    }
    case ZM_ACTION_ALL_PERKS:
        return all_perks();
    case ZM_ACTION_KILL_ZOMBIES:
        return kill_zombies();
    case ZM_ACTION_NEXT_ROUND:
        return next_round();
    case ZM_ACTION_SAVE_POSITION:
        return save_position(teleport_slot);
    case ZM_ACTION_TELEPORT_SAVED:
        return teleport_to_slot(teleport_slot);
    case ZM_ACTION_FREEZE_ZOMBIES:
        return toggle_freeze_zombies();
    case ZM_ACTION_QUICK_RESTART:
        return quick_restart();
    case ZM_ACTION_TOGGLE_MENU:
    default:
        return { true, "" };
    }
}
