#pragma once

#include <lvgl.h>
#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <vector>

namespace cap_gps {

enum class KeyCommand : uint32_t {
    Copy  = 0x110000,
    Paste = 0x110001,
    Help  = 0x110002,
};

constexpr uint32_t keyCommandValue(KeyCommand command) noexcept
{
    return static_cast<uint32_t>(command);
}

// Modifier bits passed to the raw key filter.
enum KeyModifier : uint32_t {
    kKeyModShift = 1U << 0,
    kKeyModCtrl  = 1U << 1,
};

class GpsKeypad {
public:
    using KeyCallback = std::function<bool(uint32_t, const char*, bool)>;
    // Sees every evdev key before translation, modifiers included (with
    // `key` 0). `key` is the translated LVGL/ASCII key the app would get.
    // Returning true consumes the event, so the app never sees it. The input
    // method uses this to read keys with their evdev code and modifiers.
    using RawKeyFilter = std::function<bool(uint16_t code, uint32_t key, bool pressed, uint32_t modifiers)>;

    GpsKeypad() = default;
    ~GpsKeypad();

    GpsKeypad(const GpsKeypad&)            = delete;
    GpsKeypad& operator=(const GpsKeypad&) = delete;

    bool openDefault();
    bool openDevice(const std::string& path, bool require_app_keys);
    void close();
    void poll();
    lv_indev_t* indev() const;
    void setKeyCallback(KeyCallback callback);
    void setRawKeyFilter(RawKeyFilter filter);

private:
    struct KeyEvent {
        uint32_t key = 0;
        bool pressed = false;
    };

    static void readCb(lv_indev_t* indev, lv_indev_data_t* data);

    bool ensureIndev();
    void pushKeyEvent(uint16_t code, int32_t value);
    uint32_t translateKey(uint16_t code) const;
    const char* keyUtf8(uint32_t key) const;
    bool shiftPressed() const;
    uint32_t modifiers() const;

    lv_indev_t* _indev = nullptr;
    std::vector<int> _event_fds;
    std::deque<KeyEvent> _pending_keys;
    KeyCallback _key_callback;
    RawKeyFilter _raw_key_filter;
    uint32_t _last_key        = 0;
    bool _left_shift_pressed  = false;
    bool _right_shift_pressed = false;
    bool _left_ctrl_pressed   = false;
    bool _right_ctrl_pressed  = false;
};

}  // namespace cap_gps
