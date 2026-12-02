#pragma once

// Pure decisions of the Japanese input (fcitx5) bridge, kept free of GLib and
// of the fcitx5 client so they can be tested without a D-Bus session.

#include <lvgl.h>

#include <cstdint>
#include <string>
#include <string_view>

namespace cap_gps {
namespace ime_policy {

// X keysyms fcitx5 forwards back to the client (ForwardKey).
inline constexpr uint32_t kXkBackSpace = 0xff08;
inline constexpr uint32_t kXkTab       = 0xff09;
inline constexpr uint32_t kXkReturn    = 0xff0d;
inline constexpr uint32_t kXkEscape    = 0xff1b;
inline constexpr uint32_t kXkHome      = 0xff50;
inline constexpr uint32_t kXkLeft      = 0xff51;
inline constexpr uint32_t kXkUp        = 0xff52;
inline constexpr uint32_t kXkRight     = 0xff53;
inline constexpr uint32_t kXkDown      = 0xff54;
inline constexpr uint32_t kXkEnd       = 0xff57;
inline constexpr uint32_t kXkKpEnter   = 0xff8d;
inline constexpr uint32_t kXkDelete    = 0xffff;

// Key the app understands for a keysym fcitx5 hands back, or 0 when the app
// has no use for it. Printable keysyms map to their ASCII value; anything
// beyond ASCII arrives as a commit instead.
constexpr uint32_t appKeyForForwardedKeysym(uint32_t keysym)
{
    switch (keysym) {
        case kXkReturn:
        case kXkKpEnter:
            return LV_KEY_ENTER;
        case kXkBackSpace:
            return LV_KEY_BACKSPACE;
        case kXkDelete:
            return LV_KEY_DEL;
        case kXkEscape:
            return LV_KEY_ESC;
        case kXkLeft:
            return LV_KEY_LEFT;
        case kXkRight:
            return LV_KEY_RIGHT;
        case kXkUp:
            return LV_KEY_UP;
        case kXkDown:
            return LV_KEY_DOWN;
        case kXkHome:
            return LV_KEY_HOME;
        case kXkEnd:
            return LV_KEY_END;
        case kXkTab:
            return LV_KEY_NEXT;
        default:
            return keysym >= 0x20 && keysym <= 0x7e ? keysym : 0;
    }
}

// Code point the keypad text key carries, for the keysym offered to fcitx5.
// Only printable ASCII is text; LVGL control keys and app commands are not.
constexpr uint32_t textCodepointForKey(uint32_t key)
{
    return key >= 0x20 && key <= 0x7e ? key : 0;
}

// The launcher stores the "Japanese Input" setting (Settings -> Keyboard) as
// "ime_enabled" in ~/.config/cardputerzero/config.json; 1/true is on, 0/false
// is off, and anything else (including a missing key) keeps `fallback`.
inline bool enabledFromConfigJson(std::string_view json, bool fallback)
{
    constexpr std::string_view kKey = "\"ime_enabled\"";
    const std::size_t key = json.find(kKey);
    if (key == std::string_view::npos) return fallback;
    std::size_t index = key + kKey.size();
    const auto skip_space = [&] {
        while (index < json.size() && (json[index] == ' ' || json[index] == '\t' || json[index] == '\n' ||
                                       json[index] == '\r'))
            ++index;
    };
    skip_space();
    if (index >= json.size() || json[index] != ':') return fallback;
    ++index;
    skip_space();
    const bool quoted = index < json.size() && json[index] == '"';
    if (quoted) ++index;
    std::size_t end = index;
    while (end < json.size() && json[end] != '"' && json[end] != ',' && json[end] != '}' && json[end] != ' ' &&
           json[end] != '\n' && json[end] != '\r' && json[end] != '\t')
        ++end;
    const std::string_view value = json.substr(index, end - index);
    if (value == "1" || value == "true") return true;
    if (value == "0" || value == "false") return false;
    return fallback;
}

// Mode badge: "A" for direct (Latin) input, "あ" for a Japanese engine, else
// a short name of the active input method.
inline std::string badgeForInputMethod(std::string_view unique_name, std::string_view name,
                                       std::string_view language)
{
    if (unique_name.empty() || unique_name.rfind("keyboard-", 0) == 0) return "A";
    if (language.rfind("ja", 0) == 0) return "\xE3\x81\x82";  // あ
    const std::string_view label = name.empty() ? unique_name : name;
    return std::string(label.substr(0, 3));
}

constexpr bool isComposingInputMethod(std::string_view unique_name)
{
    return !unique_name.empty() && unique_name.substr(0, 9) != "keyboard-";
}

}  // namespace ime_policy
}  // namespace cap_gps
