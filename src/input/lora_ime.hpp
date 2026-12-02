#pragma once

// Japanese input through fcitx5, the same engine the CardputerZero launcher
// (APPLaunch) uses. The app is a separate process from the launcher, so it
// opens its own fcitx5 input context on the D-Bus session bus.
//
// Keys from the keypad are offered to fcitx5 while a text field has focus;
// keys it consumes never reach the app, committed text arrives through
// Callbacks::commit, and the pre-edit text and candidates are drawn on
// lv_layer_top(). When fcitx5 is not running, every key passes through.
//
// Built with the fcitx5 bridge only in device builds with Japanese input
// enabled; otherwise a stub that passes every key through is compiled.
// Every method must be called from the LVGL thread.

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace cap_gps {

class LoraIme {
public:
    struct Callbacks {
        std::function<void(const std::string&)> commit;  // UTF-8 text to insert
        std::function<void(uint32_t key)> forward_key;   // key fcitx5 handed back
    };

    LoraIme();
    ~LoraIme();
    LoraIme(const LoraIme&)            = delete;
    LoraIme& operator=(const LoraIme&) = delete;

    void start(Callbacks callbacks);
    void stop();

    // Whether a field that accepts Japanese text currently has focus.
    void setTextFocus(bool text_active);

    // Raw key from the keypad (see GpsKeypad::RawKeyFilter). Returns true
    // when fcitx5 consumed it.
    bool filterKey(uint16_t code, uint32_t key, bool pressed, uint32_t modifiers);

    // True when fcitx5 is connected and a Japanese (non-keyboard) input
    // method is selected, so the next text key should start a composition.
    bool composingMode() const;

    // Whether this build contains the fcitx5 bridge.
    static bool supported();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace cap_gps
