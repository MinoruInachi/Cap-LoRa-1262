#pragma once

#include "hal/gps_lvgl_hal.hpp"
#include "input/gps_keypad.hpp"
#include "input/lora_ime.hpp"
#include "views/lora_screen.hpp"

#include <cstdint>

namespace cap_lora {

class LoraApp {
public:
    LoraApp() = default;
    ~LoraApp();
    LoraApp(const LoraApp&) = delete;
    LoraApp& operator=(const LoraApp&) = delete;

    void start();
    void stop();
    bool onLvglKeyState(uint32_t key, const char* utf8, bool pressed);
    // Keypad events before translation; routes them through Japanese input.
    bool onRawKey(uint16_t code, uint32_t key, bool pressed, uint32_t modifiers);
    void tick(uint32_t now_ms);
    bool quitRequested() const { return quit_requested_ || screen_.exitRequested(); }

private:
    LoraScreen screen_;
    cap_gps::LoraIme ime_;
    lv_group_t* input_group_ = nullptr;
    bool started_ = false;
    bool quit_requested_ = false;

    static void onKeyboardEvent(lv_event_t* event);
    void setupInputGroup();
};

}  // namespace cap_lora
