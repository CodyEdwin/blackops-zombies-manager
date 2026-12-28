/*
 * hotkeys.hpp - Hotkey parsing, capture and polling for the overlay.
 *
 * Bindings are stored as canonical strings such as "F1", "Ctrl+Shift+G",
 * "Insert", "Mouse4". The manager displays the same names from config.ini.
 */
#ifndef ZM_HOTKEYS_HPP
#define ZM_HOTKEYS_HPP

#include <windows.h>
#include <functional>
#include <string>

#include "zm_actions.h"
#include "config.hpp"

struct Hotkey {
    int  vk = 0;          /* Windows virtual-key code, 0 = unbound */
    bool ctrl = false;
    bool alt = false;
    bool shift = false;

    bool valid() const { return vk != 0; }
};

/* Parse a binding string. Returns false for invalid/empty input. */
bool hotkey_parse(const std::string &text, Hotkey &out);

/* Format a key + modifier combination into the canonical binding string. */
std::string hotkey_format(int vk, bool ctrl, bool alt, bool shift);

/* Name of a single virtual key (e.g. "F1", "Insert", "Mouse4"). */
std::string hotkey_key_name(int vk);

/* Human description for tooltips, e.g. "Control + F1". */
std::string hotkey_describe(const std::string &binding);

class HotkeyManager {
public:
    /* cfg must outlive the manager; it is mutated in place on rebind. */
    void init(ZMConfig *cfg);
    void reload();

    const std::string &binding(ZmActionId id) const;
    const Hotkey &parsed(ZmActionId id) const;

    /* Validate and persist a new binding. Empty string resets to default. */
    bool set_binding(ZmActionId id, const std::string &binding);
    void reset_default(ZmActionId id);
    void reset_all();

    /* Fire callbacks on rising edge while `active` is true (polling path). */
    void poll(bool active, const std::function<void(ZmActionId)> &fire);

    /* Match a key-down / mouse-button-down message against current bindings.
     * Returns the matching action or ZM_ACTION_COUNT when nothing matches.
     * This is the primary dispatch path because it works reliably under Wine
     * where GetAsyncKeyState polling can miss very short key taps. */
    ZmActionId find_matching(int vk, bool ctrl, bool alt, bool shift) const;

    /* Click-to-capture state, driven from the overlay WndProc hook. */
    bool capturing() const { return capture_action_ >= 0; }
    ZmActionId capture_action() const { return static_cast<ZmActionId>(capture_action_); }
    void begin_capture(ZmActionId id);
    void cancel_capture();
    /* Returns true if the message was consumed while capturing. */
    bool handle_capture_message(UINT msg, WPARAM wParam, LPARAM lParam);

private:
    ZMConfig *cfg_ = nullptr;
    Hotkey parsed_[ZM_ACTION_COUNT];
    bool prev_down_[ZM_ACTION_COUNT] = {};
    int capture_action_ = -1;

    bool finish_capture(int vk, bool ctrl, bool alt, bool shift);
};

#endif /* ZM_HOTKEYS_HPP */
