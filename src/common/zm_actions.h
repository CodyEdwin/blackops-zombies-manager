/*
 * zm_actions.h - Shared contract between the Linux Zombies Manager and the
 *                32-bit mod menu overlay.
 *
 * This header is intentionally plain C so it can be included from both C
 * (manager) and C++ (overlay) translation units. It keeps action ids,
 * configuration keys, default hotkeys and environment variable names in one
 * place so the launcher's hotkey reference can never drift from the overlay's
 * live bindings.
 */
#ifndef ZM_ACTIONS_H
#define ZM_ACTIONS_H

#ifdef __cplusplus
extern "C" {
#endif

/* Human-readable version shown by the manager (--version / About tab) and
 * written to the overlay log. Keep in sync with CHANGELOG.md. */
#define ZM_VERSION "0.6.0"

/* Configuration file format version. Bump when defaults change in a
 * non-backwards-compatible way; parsers remain tolerant of missing keys. */
#define ZM_CONFIG_VERSION 1

/* Application identifiers and default file names. */
#define ZM_APP_ID              "blackops-zombies-manager"
#define ZM_APP_NAME            "Black Ops Zombies Manager"
#define ZM_CONFIG_FILE_NAME    "config.ini"
#define ZM_LOG_DIR_NAME        "logs"
#define ZM_MOD_LOG_FILE_NAME   "modmenu.log"
#define ZM_MANAGER_LOG_FILE    "manager.log"

/* Environment variables passed from the launcher to the injector and the
 * injected DLL. Paths are Windows (Wine Z:\) paths when consumed by the DLL. */
#define ZM_ENV_CONFIG  "ZOMBIES_MANAGER_CONFIG"
#define ZM_ENV_LOG     "ZOMBIES_MANAGER_LOG"
#define ZM_ENV_GAME    "ZOMBIES_MANAGER_GAME_DIR"
#define ZM_ENV_PREFIX  "ZOMBIES_MANAGER_PREFIX"

/* Default game locations for the tested Wine prefix. */
#define ZM_DEFAULT_WINE_PREFIX "~/.wine"
#define ZM_DEFAULT_WINE_BINARY "wine"
#define ZM_DEFAULT_GAME_SUBDIR \
    "drive_c/Program Files (x86)/Activision/Call of Duty - Black Ops"
#define ZM_DEFAULT_MAP_ID "zombie_theater"

/* Default hotkeys live in one table used by both binaries. Every hotkeyable
 * action has a stable config key ([hotkeys] section of config.ini). */
typedef enum ZmActionId {
    ZM_ACTION_TOGGLE_MENU = 0,
    ZM_ACTION_GOD_MODE,
    ZM_ACTION_NOCLIP,
    ZM_ACTION_ADD_POINTS,
    ZM_ACTION_MAX_AMMO,
    ZM_ACTION_GIVE_UPGRADED,
    ZM_ACTION_ALL_PERKS,
    ZM_ACTION_KILL_ZOMBIES,
    ZM_ACTION_NEXT_ROUND,
    ZM_ACTION_SAVE_POSITION,
    ZM_ACTION_TELEPORT_SAVED,
    ZM_ACTION_FREEZE_ZOMBIES,
    ZM_ACTION_QUICK_RESTART,
    ZM_ACTION_SCREENSHOT,
    ZM_ACTION_COUNT
} ZmActionId;

typedef struct ZmHotkeyDefault {
    ZmActionId  id;
    const char *config_key;   /* key in [hotkeys] */
    const char *default_key;  /* canonical key string, see hotkeys.cpp */
    const char *label;        /* short label for menus */
    const char *description;  /* one-line explanation for the manager */
} ZmHotkeyDefault;

/*
 * Keep the order in sync with ZmActionId. The table is `static` so each
 * translation unit that includes this header gets a private read-only copy
 * without needing a shared library or link-time dependency.
 */
static const ZmHotkeyDefault ZM_HOTKEY_DEFAULTS[] = {
    { ZM_ACTION_TOGGLE_MENU,    "toggle_menu",       "+",      "Toggle mod menu",         "Show or hide the in-game overlay (plus key)" },
    { ZM_ACTION_GOD_MODE,       "god_mode",          "F1",     "God mode",                "Toggle invulnerability in solo Zombies" },
    { ZM_ACTION_NOCLIP,         "noclip",            "F2",     "Noclip",                  "Toggle flying / no collision" },
    { ZM_ACTION_ADD_POINTS,     "add_points",        "F3",     "Add 1000 points",         "Add 1000 points to the local player" },
    { ZM_ACTION_MAX_AMMO,       "max_ammo",          "F4",     "Max ammo",                "Refill ammunition for the current weapon" },
    { ZM_ACTION_GIVE_UPGRADED,  "give_upgraded",     "F5",     "Give upgraded weapon",    "Give a Pack-a-Punch upgraded weapon" },
    { ZM_ACTION_ALL_PERKS,      "all_perks",         "F6",     "Give all perks",          "Grant every Zombies perk" },
    { ZM_ACTION_KILL_ZOMBIES,   "kill_zombies",      "F7",     "Kill all zombies",        "Kill every active zombie on the map" },
    { ZM_ACTION_NEXT_ROUND,     "next_round",        "F8",     "Next round",              "Finish the current round and start the next" },
    { ZM_ACTION_SAVE_POSITION,  "save_position",     "F9",     "Save position",           "Store the current player coordinates" },
    { ZM_ACTION_TELEPORT_SAVED, "teleport_saved",    "F10",    "Teleport to saved",       "Return to the stored coordinates" },
    { ZM_ACTION_FREEZE_ZOMBIES, "freeze_zombies",    "F11",    "Freeze zombies",          "Toggle zombie movement / AI freeze" },
    { ZM_ACTION_QUICK_RESTART,  "quick_restart",     "F12",    "Quick restart",           "Restart the current Zombies map" },
    { ZM_ACTION_SCREENSHOT,     "screenshot",        "-",      "Screenshot",              "Save a BMP screenshot (with overlay) to the screenshots folder" }
};

#define ZM_HOTKEY_DEFAULT_COUNT \
    ((int)(sizeof(ZM_HOTKEY_DEFAULTS) / sizeof(ZM_HOTKEY_DEFAULTS[0])))

/* Return the default hotkey string for an action, or "" when unknown. */
static inline const char *zm_hotkey_default_key(ZmActionId id)
{
    int i;
    for (i = 0; i < ZM_HOTKEY_DEFAULT_COUNT; ++i) {
        if (ZM_HOTKEY_DEFAULTS[i].id == id) {
            return ZM_HOTKEY_DEFAULTS[i].default_key;
        }
    }
    return "";
}

/* Return the canonical config key for an action, or "" when unknown. */
static inline const char *zm_hotkey_config_key(ZmActionId id)
{
    int i;
    for (i = 0; i < ZM_HOTKEY_DEFAULT_COUNT; ++i) {
        if (ZM_HOTKEY_DEFAULTS[i].id == id) {
            return ZM_HOTKEY_DEFAULTS[i].config_key;
        }
    }
    return "";
}

#ifdef __cplusplus
}
#endif

#endif /* ZM_ACTIONS_H */
