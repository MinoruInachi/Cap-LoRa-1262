#include "core/lora_app.hpp"

#include <lvgl.h>
#include <spdlog/spdlog.h>

namespace cap_lora {

LoraApp::~LoraApp()
{
    stop();
}

void LoraApp::start()
{
    if (started_) return;
    started_ = true;
    quit_requested_ = false;
    lv_obj_set_style_bg_color(lv_screen_active(), lv_color_hex(0x0B0C0E), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(lv_screen_active(), LV_OPA_COVER, LV_PART_MAIN);
    setupInputGroup();
    screen_.onEnter(lv_screen_active());
    ime_.start({[this](const std::string& text) { screen_.insertText(text); },
                [this](uint32_t key) { (void)onLvglKeyState(key, "", true); }});
    // A partially constructed LVGL tree cannot service input or timers.  Keep
    // the app marked started so stop() performs its normal cleanup, but ask
    // the main loop to terminate instead of spinning forever on a dead page.
    if (!screen_.active()) quit_requested_ = true;
}

void LoraApp::stop()
{
    if (!started_) return;
    // The input method draws on lv_layer_top(); release it before the page.
    ime_.stop();
    screen_.onExit();
    if (input_group_) {
#if LV_USE_SDL
        lv_indev_t* indev = lv_indev_get_next(nullptr);
        while (indev) {
            if (lv_indev_get_type(indev) == LV_INDEV_TYPE_KEYPAD)
                lv_indev_remove_event_cb_with_user_data(indev, onKeyboardEvent, this);
            indev = lv_indev_get_next(indev);
        }
#endif
        lv_group_del(input_group_);
        input_group_ = nullptr;
    }
    started_ = false;
    spdlog::info("LoraApp: stop complete");
}

bool LoraApp::onLvglKeyState(uint32_t key, const char* utf8, bool pressed)
{
    if (!pressed) return true;
    try {
        if (key >= 0x20 && key <= 0x7e) {
            (void)utf8;
        }
        const bool handled = screen_.handleKey(key);
        // Exit keys from the normal views are deliberately left unhandled by
        // LoraScreen. Only set the flag here; the main loop owns teardown and
        // establishes the shutdown deadline first. In the send view ESC and
        // Backspace remain handled locally as cancel/edit commands.
        if (!handled && (key == LV_KEY_ESC || key == LV_KEY_BACKSPACE || key == LV_KEY_DEL))
            quit_requested_ = true;
        return handled;
    } catch (...) {
        // Keyboard callbacks run from both the evdev poll path and LVGL's SDL
        // event path. Do not let an unexpected UI exception unwind into either
        // loop; let main perform the regular, deadline-protected shutdown.
        quit_requested_ = true;
        return true;
    }
}

bool LoraApp::onRawKey(uint16_t code, uint32_t key, bool pressed, uint32_t modifiers)
{
    try {
        ime_.setTextFocus(screen_.textInputActive());
        // In Japanese mode, a text key on the message list opens an empty
        // editor and becomes the first key of the composition, instead of
        // being typed as a Latin letter before the input method has focus.
        if (pressed && modifiers == 0 && ime_.composingMode() && !screen_.textInputActive() &&
            screen_.beginComposeForKey(key))
            ime_.setTextFocus(screen_.textInputActive());
        return ime_.filterKey(code, key, pressed, modifiers);
    } catch (...) {
        quit_requested_ = true;
        return true;
    }
}

void LoraApp::tick(uint32_t now_ms)
{
    ime_.setTextFocus(screen_.textInputActive());
    screen_.tick(now_ms);
    if (started_ && !screen_.active()) quit_requested_ = true;
}

void LoraApp::onKeyboardEvent(lv_event_t* event)
{
    if (!event) return;
    auto* self = static_cast<LoraApp*>(lv_event_get_user_data(event));
    auto* indev = static_cast<lv_indev_t*>(lv_event_get_target(event));
    if (!self || !indev || lv_indev_get_state(indev) != LV_INDEV_STATE_PRESSED) return;
    const uint32_t key = lv_indev_get_key(indev);
    char utf8[2] = {0, 0};
    if (key >= 0x20 && key < 0x7f) utf8[0] = static_cast<char>(key);
    (void)self->onLvglKeyState(key, utf8, true);
}

void LoraApp::setupInputGroup()
{
    if (input_group_) return;
    input_group_ = lv_group_create();
    if (!input_group_) return;
    lv_indev_t* indev = lv_indev_get_next(nullptr);
    while (indev) {
        if (lv_indev_get_type(indev) == LV_INDEV_TYPE_KEYPAD) {
            lv_indev_set_group(indev, input_group_);
#if LV_USE_SDL
            lv_indev_add_event_cb(indev, onKeyboardEvent, LV_EVENT_KEY, this);
#endif
        }
        indev = lv_indev_get_next(indev);
    }
}

}  // namespace cap_lora
