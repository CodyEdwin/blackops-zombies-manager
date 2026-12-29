/*
 * cheats.cpp - Modular solo/offline cheat suite for the in-game mod menu.
 */
#include "cheats.hpp"

#include "log.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {

/*
 * Curated list of BO1 Zombies weapon script ids for the give console command.
 * Every base weapon is immediately followed by its Pack-a-Punch variant so
 * upgraded weapons are directly selectable in the Weapons tab as well as via
 * the "Give Pack-a-Punch" button / F5 hotkey. IDs follow the verified BO1
 * Zombies asset names (e.g. rottweil72_zm = Olympia, ithaca_zm = Stakeout,
 * m16_gl_upgraded_zm = upgraded M16, zombie_cymbal_monkey = Monkey Bomb).
 * The Weapons tab also exposes a custom id field for any other script name.
 */
const WeaponOption kWeapons[] = {
    { "M1911",                  "m1911_zm",                  "m1911_upgraded_zm" },
    { "M1911 (Upgraded)",       "m1911_upgraded_zm",         "m1911_upgraded_zm" },
    { "Python",                 "python_zm",                 "python_upgraded_zm" },
    { "Python (Upgraded)",      "python_upgraded_zm",        "python_upgraded_zm" },
    { "CZ75",                   "cz75_zm",                   "cz75_upgraded_zm" },
    { "CZ75 (Upgraded)",        "cz75_upgraded_zm",          "cz75_upgraded_zm" },
    { "CZ75 Dual Wield",        "cz75dw_zm",                 "cz75dw_upgraded_zm" },
    { "CZ75 Dual Wield (Upgraded)", "cz75dw_upgraded_zm",    "cz75dw_upgraded_zm" },
    { "Olympia",                "rottweil72_zm",             "rottweil72_upgraded_zm" },
    { "Olympia (Upgraded)",     "rottweil72_upgraded_zm",    "rottweil72_upgraded_zm" },
    { "M14",                    "m14_zm",                    "m14_upgraded_zm" },
    { "M14 (Upgraded)",         "m14_upgraded_zm",           "m14_upgraded_zm" },
    { "MP5K",                   "mp5k_zm",                   "mp5k_upgraded_zm" },
    { "MP5K (Upgraded)",        "mp5k_upgraded_zm",          "mp5k_upgraded_zm" },
    { "AK-74u",                 "ak74u_zm",                  "ak74u_upgraded_zm" },
    { "AK-74u (Upgraded)",      "ak74u_upgraded_zm",         "ak74u_upgraded_zm" },
    { "Stakeout",               "ithaca_zm",                 "ithaca_upgraded_zm" },
    { "Stakeout (Upgraded)",    "ithaca_upgraded_zm",        "ithaca_upgraded_zm" },
    { "M16",                    "m16_zm",                    "m16_gl_upgraded_zm" },
    { "M16 (Upgraded)",         "m16_gl_upgraded_zm",        "m16_gl_upgraded_zm" },
    { "G11",                    "g11_lps_zm",                "g11_lps_upgraded_zm" },
    { "G11 (Upgraded)",         "g11_lps_upgraded_zm",       "g11_lps_upgraded_zm" },
    { "FAMAS",                  "famas_zm",                  "famas_upgraded_zm" },
    { "FAMAS (Upgraded)",       "famas_upgraded_zm",         "famas_upgraded_zm" },
    { "MP40",                   "mp40_zm",                   "mp40_upgraded_zm" },
    { "MP40 (Upgraded)",        "mp40_upgraded_zm",          "mp40_upgraded_zm" },
    { "MPL",                    "mpl_zm",                    "mpl_upgraded_zm" },
    { "MPL (Upgraded)",         "mpl_upgraded_zm",           "mpl_upgraded_zm" },
    { "PM63",                   "pm63_zm",                   "pm63_upgraded_zm" },
    { "PM63 (Upgraded)",        "pm63_upgraded_zm",          "pm63_upgraded_zm" },
    { "Spectre",                "spectre_zm",                "spectre_upgraded_zm" },
    { "Spectre (Upgraded)",     "spectre_upgraded_zm",       "spectre_upgraded_zm" },
    { "SPAS-12",                "spas_zm",                   "spas_upgraded_zm" },
    { "SPAS-12 (Upgraded)",     "spas_upgraded_zm",          "spas_upgraded_zm" },
    { "HS10",                   "hs10_zm",                   "hs10_upgraded_zm" },
    { "HS10 (Upgraded)",        "hs10_upgraded_zm",          "hs10_upgraded_zm" },
    { "AUG",                    "aug_acog_zm",               "aug_acog_mk_upgraded_zm" },
    { "AUG (Upgraded)",         "aug_acog_mk_upgraded_zm",   "aug_acog_mk_upgraded_zm" },
    { "Galil",                  "galil_zm",                  "galil_upgraded_zm" },
    { "Galil (Upgraded)",       "galil_upgraded_zm",         "galil_upgraded_zm" },
    { "Commando",               "commando_zm",               "commando_upgraded_zm" },
    { "Commando (Upgraded)",    "commando_upgraded_zm",      "commando_upgraded_zm" },
    { "FN FAL",                 "fnfal_zm",                  "fnfal_upgraded_zm" },
    { "FN FAL (Upgraded)",      "fnfal_upgraded_zm",         "fnfal_upgraded_zm" },
    { "Dragunov",               "dragunov_zm",               "dragunov_upgraded_zm" },
    { "Dragunov (Upgraded)",    "dragunov_upgraded_zm",      "dragunov_upgraded_zm" },
    { "L96A1",                  "l96a1_zm",                  "l96a1_upgraded_zm" },
    { "L96A1 (Upgraded)",       "l96a1_upgraded_zm",         "l96a1_upgraded_zm" },
    { "RPK",                    "rpk_zm",                    "rpk_upgraded_zm" },
    { "RPK (Upgraded)",         "rpk_upgraded_zm",           "rpk_upgraded_zm" },
    { "HK21",                   "hk21_zm",                   "hk21_upgraded_zm" },
    { "HK21 (Upgraded)",        "hk21_upgraded_zm",          "hk21_upgraded_zm" },
    { "M72 LAW",                "m72_law_zm",                "m72_law_upgraded_zm" },
    { "M72 LAW (Upgraded)",     "m72_law_upgraded_zm",       "m72_law_upgraded_zm" },
    { "China Lake",             "china_lake_zm",             "china_lake_upgraded_zm" },
    { "China Lake (Upgraded)",  "china_lake_upgraded_zm",    "china_lake_upgraded_zm" },
    { "Ray Gun",                "ray_gun_zm",                "ray_gun_upgraded_zm" },
    { "Ray Gun (Upgraded)",     "ray_gun_upgraded_zm",       "ray_gun_upgraded_zm" },
    { "Thundergun",             "thundergun_zm",             "thundergun_upgraded_zm" },
    { "Thundergun (Upgraded)",  "thundergun_upgraded_zm",    "thundergun_upgraded_zm" },
    { "Freeze Gun",             "freezegun_zm",              "freezegun_upgraded_zm" },
    { "Freeze Gun (Upgraded)",  "freezegun_upgraded_zm",     "freezegun_upgraded_zm" },
    { "Crossbow",               "crossbow_explosive_zm",     "crossbow_explosive_upgraded_zm" },
    { "Crossbow (Upgraded)",    "crossbow_explosive_upgraded_zm", "crossbow_explosive_upgraded_zm" },
    { "Ballistic Knife",        "knife_ballistic_zm",        "knife_ballistic_upgraded_zm" },
    { "Ballistic Knife (Upgraded)", "knife_ballistic_upgraded_zm", "knife_ballistic_upgraded_zm" },
    { "Bowie Knife",            "bowie_knife_zm",            "bowie_knife_zm" },
    { "Monkey Bomb",            "zombie_cymbal_monkey",      "zombie_cymbal_monkey" }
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

/* Derive the Pack-a-Punch variant id when the weapon is not in the curated
 * table (keeps the custom weapon id field useful). */
std::string upgraded_id_fallback(const std::string &id)
{
    if (id.find("_upgraded_zm") != std::string::npos) {
        return id;
    }
    if (id.size() > 3 && id.compare(id.size() - 3, 3, "_zm") == 0) {
        return id.substr(0, id.size() - 3) + "_upgraded_zm";
    }
    return id + "_upgraded_zm";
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
    /* Advancing a round is done by finishing the current one: Kill All deals
     * real engine damage, so the round script runs its normal end-of-round
     * sequence and starts the next round. */
    return bridge_ != nullptr && bridge_->kill_all_available();
}

bool Cheats::position_supported() const
{
    return bridge_ != nullptr && bridge_->position_available();
}

bool Cheats::perks_supported() const
{
    return bridge_ != nullptr && bridge_->perks_available();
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
    ActionResult r = bridge_->execute_console("give ammo");
    if (r.ok) {
        r.message = "Refill ammo submitted (console: give ammo)";
    }
    return r;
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

ActionResult Cheats::next_round()
{
    if (bridge_ == nullptr) {
        return { false, "Game bridge not initialised" };
    }
    if (!bridge_->kill_all_available()) {
        return unavailable("Next round");
    }
    const int alive = bridge_->alive_zombie_count();
    if (alive <= 0) {
        return { true, "No living zombies; the round is already ending" };
    }
    /* Remember the current wave's base (max) health. Any zombie of this round,
     * including late spawns, has max health <= baseline; the following round's
     * zombies have strictly higher max health (until the 1,000,000 cap).
     * tick_finish_round() keeps clearing same-round spawns and stops when the
     * next round's zombies appear. */
    finish_baseline_hp_ = bridge_->alive_zombie_max_health();
    finish_started_ms_ = GetTickCount();
    finish_empty_since_ms_ = 0;
    finish_round_pending_ = true;
    const int killed = bridge_->kill_all_zombies();
    if (killed <= 0) {
        finish_round_pending_ = false;
        return { false, "Could not finish the remaining zombies" };
    }
    char msg[128];
    snprintf(msg, sizeof(msg), "Finishing round: killed %d zombie(s); clearing late spawns...", killed);
    return { true, msg };
}

void Cheats::tick_finish_round()
{
    if (!finish_round_pending_ || bridge_ == nullptr) {
        return;
    }
    const unsigned long now = GetTickCount();
    if (now - finish_started_ms_ > 45000ul) {
        ZM_LOG_INFO("Next Round: timed out waiting for the next wave");
        finish_round_pending_ = false;
        return;
    }
    const int alive = bridge_->alive_zombie_count();
    if (alive <= 0) {
        if (finish_empty_since_ms_ == 0) {
            finish_empty_since_ms_ = now;
        }
        return;
    }
    const int max_hp = bridge_->alive_zombie_max_health();
    const bool health_capped = finish_baseline_hp_ >= 1000000;
    const bool new_round = health_capped
        ? (finish_empty_since_ms_ != 0 && now - finish_empty_since_ms_ >= 2500ul)
        : (max_hp > finish_baseline_hp_);
    if (new_round) {
        ZM_LOG_INFO("Next Round: next round started (zombie base health %d -> %d)",
                    finish_baseline_hp_, max_hp);
        finish_round_pending_ = false;
        finish_empty_since_ms_ = 0;
        return;
    }
    /* Still the same round (late spawns / leftover zombies): keep clearing. */
    bridge_->kill_all_zombies();
    finish_empty_since_ms_ = 0;
}

ActionResult Cheats::powerup_nuke()
{
    if (bridge_ == nullptr) {
        return { false, "Game bridge not initialised" };
    }
    if (!bridge_->kill_all_available()) {
        return unavailable("Nuke");
    }
    const int killed = bridge_->alive_zombie_count() > 0 ? bridge_->kill_all_zombies() : 0;
    const bool points_ok = bridge_->memory().points_ready() &&
                           bridge_->memory().add_points(400);
    if (killed <= 0 && !points_ok) {
        return { true, "Nuke: no zombies alive" };
    }
    char msg[128];
    if (points_ok) {
        snprintf(msg, sizeof(msg), "Nuke: killed %d zombie(s), +400 points", killed);
    } else {
        snprintf(msg, sizeof(msg), "Nuke: killed %d zombie(s) (points field unavailable)", killed);
    }
    return { true, msg };
}

ActionResult Cheats::powerup_max_ammo()
{
    if (bridge_ == nullptr) {
        return { false, "Game bridge not initialised" };
    }
    ActionResult r = bridge_->execute_console("give ammo");
    if (r.ok) {
        r.message = "Max Ammo: give ammo submitted (current weapon clip + reserve)";
    }
    return r;
}

bool Cheats::instakill_active()
{
    if (!instakill_on_) {
        return false;
    }
    if ((long)(GetTickCount() - instakill_until_ms_) >= 0) {
        instakill_on_ = false;
        ZM_LOG_INFO("Insta-Kill expired (30 s window ended)");
        return false;
    }
    return true;
}

ActionResult Cheats::toggle_instakill()
{
    if (instakill_active()) {
        instakill_on_ = false;
        return { true, "Insta-Kill OFF" };
    }
    instakill_on_ = true;
    instakill_until_ms_ = GetTickCount() + 30000ul;
    return { true, "Insta-Kill ON for 30 s (player damage x100)" };
}

void Cheats::tick_triggerbot(const WorldState &world, const ZMConfig &cfg, bool menu_open)
{
    const unsigned long now = GetTickCount();
    auto release = [&]() {
        if (trigger_firing_ && bridge_ != nullptr) {
            bridge_->execute_console("-attack", false);
        }
        trigger_firing_ = false;
        trigger_seen_since_ms_ = 0;
    };
    if (!cfg.triggerbot_enabled || menu_open || !world.valid || bridge_ == nullptr ||
        !bridge_->console_available()) {
        if (trigger_firing_ && bridge_ != nullptr) {
            bridge_->execute_console("-attack", false);
        }
        trigger_firing_ = false;
        trigger_seen_since_ms_ = 0;
        burst_remaining_ = 0;
        return;
    }

    /* Is the crosshair on any zombie body? Tolerance scales with the body's
     * angular half-width (about 22 units) and never drops below 0.55 deg. */
    bool on_target = false;
    for (const ZombieInfo &z : world.zombies) {
        if (z.health <= 0 || z.distance > 3000.0f) {
            continue;
        }
        const Vec3 body = GameWorld::zombie_aim_point(z, false);
        const float dx = body.x - world.eye.x;
        const float dy = body.y - world.eye.y;
        const float dz = body.z - world.eye.z;
        const float len = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (len < 1.0f) {
            continue;
        }
        float cosang = (dx * world.forward.x + dy * world.forward.y + dz * world.forward.z) / len;
        cosang = std::fmax(-1.0f, std::fmin(1.0f, cosang));
        const float angle = std::acos(cosang) * 57.2957795f;
        const float tol = std::fmax(0.55f, std::atan2(22.0f, len) * 57.2957795f);
        if (angle <= tol) {
            on_target = true;
            break;
        }
    }
    if (!on_target) {
        release();
        burst_remaining_ = 0;
        return;
    }

    int burst_count = cfg.triggerbot_burst;
    if (burst_count < 1) {
        burst_count = 1;
    }
    if (burst_count > 10) {
        burst_count = 10;
    }
    unsigned long gap_ms = (unsigned long)(cfg.triggerbot_burst_gap_ms < 40
                                               ? 40
                                               : (cfg.triggerbot_burst_gap_ms > 500
                                                      ? 500
                                                      : cfg.triggerbot_burst_gap_ms));

    if (trigger_firing_) {
        if ((long)(now - trigger_release_at_ms_) >= 0) {
            /* Release the current tap. Inside a burst the next tap waits the
             * configured gap; after the last tap the fixed 90 ms pause
             * separates bursts (with burst=1 this is the original behavior). */
            release();
            if (burst_remaining_ > 0) {
                trigger_cooldown_until_ms_ = now + gap_ms;
            } else {
                trigger_cooldown_until_ms_ = now + 90ul;
            }
        }
        return;
    }
    if ((long)(now - trigger_cooldown_until_ms_) < 0) {
        return;
    }
    if (burst_remaining_ > 0) {
        /* Continue the burst: the delay and chance roll apply only to the
         * first tap. A failed tap aborts the rest of the burst. */
        ActionResult r = bridge_->execute_console("+attack");
        if (r.ok) {
            trigger_firing_ = true;
            trigger_release_at_ms_ = now + 70ul;
            burst_remaining_--;
        } else {
            burst_remaining_ = 0;
        }
        return;
    }
    if (trigger_seen_since_ms_ == 0) {
        trigger_seen_since_ms_ = now;
    }
    const unsigned long delay =
        (unsigned long)(cfg.triggerbot_delay_ms < 0 ? 0 : cfg.triggerbot_delay_ms);
    if (now - trigger_seen_since_ms_ < delay) {
        return;
    }
    int chance = cfg.triggerbot_chance;
    if (chance < 1) chance = 1;
    if (chance > 100) chance = 100;
    if (chance < 100 && (std::rand() % 100) >= chance) {
        trigger_seen_since_ms_ = now; /* failed roll: wait another delay interval */
        return;
    }
    ActionResult r = bridge_->execute_console("+attack");
    if (r.ok) {
        trigger_firing_ = true;
        trigger_release_at_ms_ = now + 70ul;
        trigger_seen_since_ms_ = 0;
        burst_remaining_ = burst_count - 1;
    }
}

void Cheats::tick_shoot_through_walls(const WorldState &world, const ZMConfig &cfg,
                                      bool menu_open)
{
    (void)menu_open;
    const unsigned long now = GetTickCount();
    const uint32_t shot_seq = g_zm_shot_seq;
    const uint32_t hit_seq = g_zm_bullet_hit_seq;
    if (!ghost_seq_init_) {
        ghost_seq_init_ = true;
        last_shot_seq_ = shot_seq;
        last_hit_seq_ = hit_seq;
    }
    const bool active = cfg.shoot_through_walls && bridge_ != nullptr &&
                        bridge_->shoot_hook_ready() && bridge_->damage_hook_ready() &&
                        world.valid && !world.zombies.empty() && !menu_open;
    if (!active) {
        last_shot_seq_ = shot_seq;
        last_hit_seq_ = hit_seq;
        for (int i = 0; i < kGhostMax; ++i) {
            ghost_shots_[i].used = false;
        }
        return;
    }

    uint32_t shot_delta = shot_seq - last_shot_seq_;
    uint32_t hit_delta = hit_seq - last_hit_seq_;
    last_shot_seq_ = shot_seq;
    last_hit_seq_ = hit_seq;

    /* 1. Real hits resolve the oldest waiting ghost shots first. */
    for (int i = 0; i < kGhostMax && hit_delta > 0; ++i) {
        if (ghost_shots_[i].used) {
            ghost_shots_[i].used = false;
            hit_delta--;
        }
    }

    /* 2. New shots: any real hit in the same frame covers a shot; leftover
     *    shots were blocked (or missed) — queue one ghost hit when the
     *    crosshair is on a zombie (same angular test as the triggerbot). */
    bool want_ghost = false;
    while (shot_delta > 0) {
        shot_delta--;
        if (hit_delta > 0) {
            hit_delta--;
        } else {
            want_ghost = true;
        }
    }
    if (want_ghost) {
        int target = -1;
        float best_angle = 1.0e9f;
        for (const ZombieInfo &z : world.zombies) {
            if (z.health <= 0 || z.distance > 3000.0f) {
                continue;
            }
            const Vec3 body = GameWorld::zombie_aim_point(z, false);
            const float dx = body.x - world.eye.x;
            const float dy = body.y - world.eye.y;
            const float dz = body.z - world.eye.z;
            const float len = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (len < 1.0f) {
                continue;
            }
            float cosang = (dx * world.forward.x + dy * world.forward.y + dz * world.forward.z) / len;
            cosang = std::fmax(-1.0f, std::fmin(1.0f, cosang));
            const float angle = std::acos(cosang) * 57.2957795f;
            const float tol = std::fmax(0.75f, std::atan2(26.0f, len) * 57.2957795f);
            if (angle <= tol && angle < best_angle) {
                best_angle = angle;
                target = z.index;
            }
        }
        if (target >= 0) {
            for (int i = 0; i < kGhostMax; ++i) {
                if (!ghost_shots_[i].used) {
                    ghost_shots_[i].used = true;
                    ghost_shots_[i].entity_index = target;
                    /* 120 ms is longer than any bullet's hitscan resolution
                     * and shorter than a typical automatic fire interval. */
                    ghost_shots_[i].due_ms = now + 120;
                    break;
                }
            }
        }
    }

    /* 3. Apply ghost hits whose resolve window elapsed without a real hit. */
    for (int i = 0; i < kGhostMax; ++i) {
        GhostShot &g = ghost_shots_[i];
        if (!g.used || (long)(now - g.due_ms) < 0) {
            continue;
        }
        g.used = false;
        const int damage = 100;
        if (bridge_->shoot_through_hit(g.entity_index, damage)) {
            ghost_hits_applied_++;
            if (ghost_last_log_ms_ == 0 || now - ghost_last_log_ms_ >= 1000) {
                ghost_last_log_ms_ = now;
                ZM_LOG_INFO("Shoot Through Walls: applied %d dmg to zombie #%d (total %d)",
                            damage, g.entity_index, ghost_hits_applied_);
            }
        }
    }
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
        /* Use the exact Pack-a-Punch asset id from the weapon table (some
         * differ from a simple suffix rule, e.g. m16_zm -> m16_gl_upgraded_zm);
         * fall back to suffixing for custom ids. */
        bool mapped = false;
        int count = 0;
        const WeaponOption *list = weapons(count);
        for (int i = 0; i < count; ++i) {
            if (id == list[i].id) {
                id = list[i].upgraded_id;
                mapped = true;
                break;
            }
        }
        if (!mapped) {
            id = upgraded_id_fallback(id);
        }
    }
    return bridge_->execute_console("give " + id);
}

ActionResult Cheats::all_perks()
{
    if (bridge_ == nullptr) {
        return { false, "Game bridge not initialised" };
    }
    if (!bridge_->perks_available()) {
        return unavailable("Perks");
    }
    /* Writes the engine perk bits (client +0x4FC/+0x1B64) for all eight
     * perks plus the Juggernog max-health and Deadshot client-flag side
     * effects, mirroring the script give_perk() logic. */
    int granted = bridge_->grant_all_perks();
    if (granted <= 0) {
        return { false, "Could not write perk state (stay in a match)" };
    }
    for (int i = 0; i < perk_count(); ++i) {
        perk_active[i] = bridge_->has_perk(i);
    }
    char msg[96];
    snprintf(msg, sizeof(msg), "Granted %d perk(s)", granted);
    return { true, msg };
}

ActionResult Cheats::grant_perk(const char *name)
{
    if (bridge_ == nullptr) {
        return { false, "Game bridge not initialised" };
    }
    int index = -1;
    for (int i = 0; i < perk_count(); ++i) {
        if (name != nullptr && std::strcmp(name, perk_name(i)) == 0) {
            index = i;
            break;
        }
    }
    if (index < 0) {
        return { false, "Unknown perk" };
    }
    if (!bridge_->perks_available()) {
        return unavailable("Perk");
    }
    if (!bridge_->grant_perk(index)) {
        return { false, "Could not write perk state (stay in a match)" };
    }
    perk_active[index] = true;
    char msg[96];
    snprintf(msg, sizeof(msg), "Granted %s", name);
    return { true, msg };
}

ActionResult Cheats::remove_perks()
{
    if (bridge_ == nullptr) {
        return { false, "Game bridge not initialised" };
    }
    if (!bridge_->perks_available()) {
        return unavailable("Remove perks");
    }
    if (!bridge_->remove_all_perks()) {
        return { false, "Could not clear perk state" };
    }
    for (int i = 0; i < perk_count(); ++i) {
        perk_active[i] = false;
    }
    return { true, "Removed all menu perks (max health restored to 100)" };
}

ActionResult Cheats::kill_zombies()
{
    if (bridge_ == nullptr) {
        return { false, "Game bridge not initialised" };
    }
    if (!bridge_->kill_all_available()) {
        return unavailable("Kill all zombies");
    }
    /* Each zombie receives lethal engine G_Damage so the normal death
     * events, kill count and round progression run. */
    int killed = bridge_->kill_all_zombies();
    if (killed <= 0) {
        return { true, "No zombies alive to kill" };
    }
    char msg[96];
    snprintf(msg, sizeof(msg), "Killed %d zombie(s)", killed);
    return { true, msg };
}

ActionResult Cheats::toggle_freeze_zombies()
{
    if (bridge_ == nullptr) {
        return { false, "Game bridge not initialised" };
    }
    if (!bridge_->memory().zombie_ready()) {
        return unavailable("Freeze zombies");
    }
    freeze_zombies_on = !freeze_zombies_on;
    bridge_->set_zombie_freeze(freeze_zombies_on);
    return { true, freeze_zombies_on ? "Zombies frozen in place" : "Zombies unfrozen" };
}

ActionResult Cheats::weaken_zombies()
{
    if (bridge_ == nullptr) {
        return { false, "Game bridge not initialised" };
    }
    if (!bridge_->memory().zombie_ready()) {
        return unavailable("Weaken zombies");
    }
    int weakened = bridge_->weaken_zombies();
    if (weakened <= 0) {
        return { true, "No zombies alive to weaken" };
    }
    char msg[96];
    snprintf(msg, sizeof(msg), "Weakened %d zombie(s) to 1 HP", weakened);
    return { true, msg };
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

ActionResult Cheats::teleport_to_zombie()
{
    if (bridge_ == nullptr) {
        return { false, "Game bridge not initialised" };
    }
    if (!bridge_->position_available()) {
        return unavailable("Teleport to zombie");
    }
    float target[3] = {};
    if (!bridge_->nearest_zombie_position(target)) {
        return { true, "No living zombies to teleport to" };
    }
    if (!bridge_->write_position(target)) {
        return { false, "Failed to write local player position" };
    }
    char msg[96];
    snprintf(msg, sizeof(msg), "Teleported to nearest zombie (%.0f, %.0f, %.0f)",
             target[0], target[1], target[2]);
    return { true, msg };
}

ActionResult Cheats::group_zombies()
{
    if (bridge_ == nullptr) {
        return { false, "Game bridge not initialised" };
    }
    if (!bridge_->memory().zombie_ready()) {
        return unavailable("Group zombies");
    }
    const int moved = bridge_->teleport_zombies_to_player();
    if (moved <= 0) {
        return { true, "No living zombies to group" };
    }
    char msg[96];
    snprintf(msg, sizeof(msg), "Grouped %d zombie(s) around you", moved);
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
    case ZM_ACTION_SCREENSHOT:
        return { true, "Screenshot requested" };
    case ZM_ACTION_TOGGLE_MENU:
    default:
        return { true, "" };
    }
}
