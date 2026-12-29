/*
 * hotkeys.cpp - Hotkey parsing, capture and polling for the overlay.
 */
#include "hotkeys.hpp"

#include "log.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {

std::string lower_copy(const std::string &s)
{
    std::string out = s;
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });
    return out;
}

struct NamedKey {
    const char *name;
    int vk;
};

const NamedKey kNamedKeys[] = {
    { "INSERT", VK_INSERT }, { "DELETE", VK_DELETE }, { "DEL", VK_DELETE },
    { "HOME", VK_HOME }, { "END", VK_END },
    { "PAGEUP", VK_PRIOR }, { "PGUP", VK_PRIOR },
    { "PAGEDOWN", VK_NEXT }, { "PGDN", VK_NEXT },
    { "UP", VK_UP }, { "DOWN", VK_DOWN }, { "LEFT", VK_LEFT }, { "RIGHT", VK_RIGHT },
    { "TAB", VK_TAB }, { "SPACE", VK_SPACE }, { "ENTER", VK_RETURN }, { "RETURN", VK_RETURN },
    { "ESC", VK_ESCAPE }, { "ESCAPE", VK_ESCAPE }, { "BACKSPACE", VK_BACK },
    { "CAPSLOCK", VK_CAPITAL }, { "PRINTSCREEN", VK_SNAPSHOT }, { "PAUSE", VK_PAUSE },
    { "SCROLLLOCK", VK_SCROLL }, { "NUMLOCK", VK_NUMLOCK },
    { "MOUSE1", VK_LBUTTON }, { "MOUSE2", VK_RBUTTON }, { "MOUSE3", VK_MBUTTON },
    { "MOUSE4", VK_XBUTTON1 }, { "MOUSE5", VK_XBUTTON2 },
    { "`", VK_OEM_3 }, { "~", VK_OEM_3 }, { "-", VK_OEM_MINUS }, { "=", VK_OEM_PLUS },
    { "+", VK_OEM_PLUS }, { "PLUS", VK_OEM_PLUS }, { "NUMPADPLUS", VK_ADD },
    { "NUMPAD+", VK_ADD }, { "ADD", VK_ADD },
    { "[", VK_OEM_4 }, { "]", VK_OEM_6 }, { "\\", VK_OEM_5 }, { ";", VK_OEM_1 },
    { "'", VK_OEM_7 }, { ",", VK_OEM_COMMA }, { ".", VK_OEM_PERIOD }, { "/", VK_OEM_2 },
    { "SPACE", VK_SPACE }
};

bool is_modifier_vk(int vk)
{
    switch (vk) {
    case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL:
    case VK_MENU: case VK_LMENU: case VK_RMENU:
    case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT:
    case VK_LWIN: case VK_RWIN:
        return true;
    default:
        return false;
    }
}

bool parse_key_token(const std::string &token, int &vk_out)
{
    std::string part = zm_trim(token);
    if (part.empty()) {
        return false;
    }
    std::string upper = part;
    std::transform(upper.begin(), upper.end(), upper.begin(),
                   [](unsigned char c) { return (char)std::toupper(c); });

    /* Function keys F1..F24. */
    if (upper.size() >= 2 && upper[0] == 'F') {
        bool digits_only = true;
        for (size_t i = 1; i < upper.size(); ++i) {
            if (!std::isdigit(static_cast<unsigned char>(upper[i]))) {
                digits_only = false;
                break;
            }
        }
        if (digits_only) {
            int n = std::atoi(upper.c_str() + 1);
            if (n >= 1 && n <= 24) {
                vk_out = VK_F1 + (n - 1);
                return true;
            }
        }
    }

    /* Single letter or digit. */
    if (part.size() == 1) {
        unsigned char c = static_cast<unsigned char>(part[0]);
        if (std::isalnum(c)) {
            vk_out = std::toupper(c);
            return true;
        }
    }

    /* VK_0xNN escape hatch for unusual keys. */
    if (upper.rfind("VK_0X", 0) == 0) {
        long value = std::strtol(upper.c_str() + 5, nullptr, 16);
        if (value > 0 && value < 256) {
            vk_out = (int)value;
            return true;
        }
    }

    for (const NamedKey &nk : kNamedKeys) {
        if (upper == nk.name) {
            vk_out = nk.vk;
            return true;
        }
    }
    return false;
}

bool is_key_down(int vk)
{
    if (vk <= 0) {
        return false;
    }
    return (GetAsyncKeyState(vk) & 0x8000) != 0;
}

} /* namespace */

std::string hotkey_key_name(int vk)
{
    if (vk >= 'A' && vk <= 'Z') {
        return std::string(1, (char)vk);
    }
    if (vk >= '0' && vk <= '9') {
        return std::string(1, (char)vk);
    }
    if (vk >= VK_F1 && vk <= VK_F24) {
        char buf[16];
        snprintf(buf, sizeof(buf), "F%d", vk - VK_F1 + 1);
        return buf;
    }
    if (vk == VK_ADD) {
        return "NumpadPlus";
    }
    for (const NamedKey &nk : kNamedKeys) {
        if (nk.vk == vk) {
            /* Prefer canonical names over aliases. */
            std::string name = nk.name;
            if (name == "DEL") name = "Delete";
            else if (name == "PGUP") name = "PageUp";
            else if (name == "PGDN") name = "PageDown";
            else if (name == "RETURN") name = "Enter";
            else if (name == "ESC") name = "Escape";
            else if (name == "~") name = "`";
            else {
                std::string out;
                bool new_word = true;
                for (char c : name) {
                    if (new_word) {
                        out.push_back((char)std::toupper((unsigned char)c));
                        new_word = false;
                    } else {
                        out.push_back((char)std::tolower((unsigned char)c));
                    }
                    if (c == ' ') new_word = true;
                }
                return out;
            }
            return name;
        }
    }
    char buf[16];
    snprintf(buf, sizeof(buf), "VK_0x%02X", vk & 0xFF);
    return buf;
}

std::string hotkey_format(int vk, bool ctrl, bool alt, bool shift)
{
    if (vk == 0) {
        return std::string();
    }
    std::string out;
    if (ctrl) out += "Ctrl+";
    if (alt) out += "Alt+";
    if (shift) out += "Shift+";
    out += hotkey_key_name(vk);
    return out;
}

bool hotkey_parse(const std::string &text, Hotkey &out)
{
    out = Hotkey();
    std::string trimmed = zm_trim(text);
    if (trimmed.empty()) {
        return false;
    }

    /* "+" is both the default mod-menu toggle and the literal plus key; handle
     * it before splitting on '+' so it does not look like an empty modifier. */
    if (trimmed == "+" || lower_copy(trimmed) == "plus") {
        out = Hotkey();
        out.vk = VK_OEM_PLUS;
        return true;
    }

    /* Split on '+', keeping a trailing '+' or a literal "+" as a key token. */
    std::vector<std::string> tokens;
    size_t start = 0;
    for (size_t i = 0; i <= trimmed.size(); ++i) {
        if (i == trimmed.size() || trimmed[i] == '+') {
            std::string token = zm_trim(trimmed.substr(start, i - start));
            if (!token.empty()) {
                tokens.push_back(token);
            }
            start = i + 1;
        }
    }
    if (tokens.empty()) {
        return false;
    }

    Hotkey result;
    int main_vk = 0;
    for (const std::string &token : tokens) {
        std::string lower = lower_copy(token);
        if (lower == "ctrl" || lower == "control") {
            result.ctrl = true;
        } else if (lower == "alt" || lower == "menu") {
            result.alt = true;
        } else if (lower == "shift") {
            result.shift = true;
        } else {
            int vk = 0;
            if (!parse_key_token(token, vk) || is_modifier_vk(vk)) {
                return false;
            }
            if (main_vk != 0) {
                return false; /* more than one non-modifier key */
            }
            main_vk = vk;
        }
    }
    if (main_vk == 0) {
        return false;
    }
    result.vk = main_vk;
    out = result;
    return true;
}

std::string hotkey_describe(const std::string &binding)
{
    Hotkey parsed;
    if (!hotkey_parse(binding, parsed)) {
        return "Unbound";
    }
    std::string out;
    if (parsed.ctrl) out += "Control + ";
    if (parsed.alt) out += "Alt + ";
    if (parsed.shift) out += "Shift + ";
    out += hotkey_key_name(parsed.vk);
    return out;
}

/* ------------------------------------------------------------------------- */
/* HotkeyManager                                                             */
/* ------------------------------------------------------------------------- */

void HotkeyManager::init(ZMConfig *cfg)
{
    cfg_ = cfg;
    reload();
}

void HotkeyManager::reload()
{
    for (int i = 0; i < ZM_ACTION_COUNT; ++i) {
        parsed_[i] = Hotkey();
        prev_down_[i] = false;
        if (cfg_ == nullptr) {
            continue;
        }
        std::string text = cfg_->hotkeys[i];
        if (text.empty()) {
            text = zm_hotkey_default_key((ZmActionId)i);
        }
        Hotkey hk;
        if (hotkey_parse(text, hk)) {
            parsed_[i] = hk;
        } else {
            ZM_LOG_WARN("Invalid hotkey for action %d: '%s'", i, text.c_str());
        }
    }
    capture_action_ = -1;
}

const std::string &HotkeyManager::binding(ZmActionId id) const
{
    static const std::string empty;
    if (cfg_ == nullptr || id < 0 || id >= ZM_ACTION_COUNT) {
        return empty;
    }
    return cfg_->hotkeys[id];
}

const Hotkey &HotkeyManager::parsed(ZmActionId id) const
{
    static const Hotkey empty;
    if (id < 0 || id >= ZM_ACTION_COUNT) {
        return empty;
    }
    return parsed_[id];
}

bool HotkeyManager::set_binding(ZmActionId id, const std::string &binding)
{
    if (cfg_ == nullptr || id < 0 || id >= ZM_ACTION_COUNT) {
        return false;
    }
    std::string canonical;
    if (zm_trim(binding).empty()) {
        canonical = zm_hotkey_default_key(id);
    } else {
        Hotkey hk;
        if (!hotkey_parse(binding, hk)) {
            return false;
        }
        canonical = hotkey_format(hk.vk, hk.ctrl, hk.alt, hk.shift);
    }
    cfg_->hotkeys[id] = canonical;
    Hotkey hk;
    parsed_[id] = hotkey_parse(canonical, hk) ? hk : Hotkey();
    prev_down_[id] = false; /* avoid firing immediately after capture */
    bool saved = config_save_hotkeys(*cfg_);
    if (!saved) {
        ZM_LOG_WARN("Could not persist hotkey for action %d to %s", (int)id,
                    cfg_->path.c_str());
    } else {
        ZM_LOG_INFO("Hotkey %s set to %s", zm_hotkey_config_key(id), canonical.c_str());
    }
    return saved;
}

void HotkeyManager::reset_default(ZmActionId id)
{
    set_binding(id, "");
}

void HotkeyManager::reset_all()
{
    if (cfg_ == nullptr) {
        return;
    }
    for (int i = 0; i < ZM_ACTION_COUNT; ++i) {
        cfg_->hotkeys[i] = zm_hotkey_default_key((ZmActionId)i);
    }
    reload();
    config_save_hotkeys(*cfg_);
}

void HotkeyManager::poll(bool active, const std::function<void(ZmActionId)> &fire)
{
    if (capture_action_ >= 0) {
        return;
    }
    if (!active) {
        for (int i = 0; i < ZM_ACTION_COUNT; ++i) {
            prev_down_[i] = false;
        }
        return;
    }
    const bool ctrl = is_key_down(VK_CONTROL);
    const bool alt = is_key_down(VK_MENU);
    const bool shift = is_key_down(VK_SHIFT);
    for (int i = 0; i < ZM_ACTION_COUNT; ++i) {
        const Hotkey &hk = parsed_[i];
        bool down = false;
        if (hk.valid()) {
            down = is_key_down(hk.vk) &&
                   (hk.ctrl == ctrl) && (hk.alt == alt) && (hk.shift == shift);
        }
        if (down && !prev_down_[i]) {
            prev_down_[i] = true;
            if (fire) {
                fire((ZmActionId)i);
            }
        } else if (!down) {
            prev_down_[i] = false;
        }
    }
}

ZmActionId HotkeyManager::find_matching(int vk, bool ctrl, bool alt, bool shift) const
{
    if (vk == 0) {
        return ZM_ACTION_COUNT;
    }
    for (int i = 0; i < ZM_ACTION_COUNT; ++i) {
        const Hotkey &hk = parsed_[i];
        if (!hk.valid()) {
            continue;
        }
        /* The plus key lives on the '=' key (requires Shift on US layouts) and
         * also exists on the numpad. A binding of "+" therefore matches both
         * VK_OEM_PLUS with any Shift state and VK_ADD. */
        bool vk_ok = hk.vk == vk;
        bool shift_ok = (hk.shift == shift);
        if (hk.vk == VK_OEM_PLUS && !hk.shift) {
            if (vk == VK_OEM_PLUS || vk == VK_ADD) {
                vk_ok = true;
                shift_ok = true;
            }
        }
        /* "-" matches both the main-row minus and the numeric keypad minus. */
        if (hk.vk == VK_OEM_MINUS && !hk.shift) {
            if (vk == VK_OEM_MINUS || vk == VK_SUBTRACT) {
                vk_ok = true;
            }
        }
        if (vk_ok && hk.ctrl == ctrl && hk.alt == alt && shift_ok) {
            return (ZmActionId)i;
        }
    }
    return ZM_ACTION_COUNT;
}

void HotkeyManager::begin_capture(ZmActionId id)
{
    capture_action_ = (int)id;
}

void HotkeyManager::cancel_capture()
{
    capture_action_ = -1;
}

bool HotkeyManager::finish_capture(int vk, bool ctrl, bool alt, bool shift)
{
    if (capture_action_ < 0) {
        return false;
    }
    ZmActionId id = (ZmActionId)capture_action_;
    capture_action_ = -1;
    std::string formatted = hotkey_format(vk, ctrl, alt, shift);
    if (formatted.empty()) {
        return true;
    }
    set_binding(id, formatted);
    return true;
}

bool HotkeyManager::handle_capture_message(UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (capture_action_ < 0) {
        return false;
    }
    switch (msg) {
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN: {
        if (lParam & (1 << 30)) {
            return true; /* key repeat */
        }
        int vk = (int)wParam;
        if (vk == VK_ESCAPE) {
            cancel_capture();
            return true;
        }
        if (is_modifier_vk(vk)) {
            return true; /* wait for the main key while modifiers are held */
        }
        bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
        bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        finish_capture(vk, ctrl, alt, shift);
        return true;
    }
    case WM_XBUTTONDOWN: {
        int button = GET_XBUTTON_WPARAM(wParam);
        int vk = (button == XBUTTON1) ? VK_XBUTTON1 : VK_XBUTTON2;
        bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
        bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        finish_capture(vk, ctrl, alt, shift);
        return true;
    }
    case WM_MBUTTONDOWN: {
        bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
        bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        finish_capture(VK_MBUTTON, ctrl, alt, shift);
        return true;
    }
    case WM_KEYUP:
    case WM_SYSKEYUP:
    case WM_CHAR:
    case WM_SYSCHAR:
    case WM_XBUTTONUP:
    case WM_MBUTTONUP:
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_RBUTTONDOWN:
    case WM_RBUTTONUP:
    case WM_MOUSEMOVE:
        return true; /* swallow other input while capture is active */
    default:
        return false;
    }
}
