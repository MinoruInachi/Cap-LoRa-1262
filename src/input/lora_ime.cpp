// fcitx5 bridge for the Cap-LoRa-1262 message editor.
//
// The D-Bus client (cp0::ime::Fcitx5Client) and the key helpers
// (cp0_ime_util.h) are compiled from the pinned launcher checkout in
// dependencies/launcher. This file is the app-side counterpart of the
// launcher's cp0_lvgl bridge (ext_components/cp0_lvgl/src/ime/
// cp0_ime_fcitx5.cpp, MIT): the launcher bridge hooks the cp0_lvgl keyboard
// queue, which this app does not use, so focus handling, key routing and the
// candidate panel are re-done here against GpsKeypad and the LoRa screen.

#include "input/lora_ime.hpp"

#include "hal/ui_fonts.hpp"
#include "input/gps_keypad.hpp"
#include "input/ime_policy.hpp"

#include "cp0_fcitx5_client.hpp"
#include "cp0_ime_util.h"

#include <gio/gio.h>
#include <lvgl.h>
#include <spdlog/spdlog.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <utility>
#include <vector>

namespace cap_gps {
namespace {

using cp0::ime::Candidate;
using cp0::ime::CurrentInputMethod;
using cp0::ime::Fcitx5Client;
using cp0::ime::PanelState;

// While a field has focus fcitx5 signals must be pumped promptly so commits
// and panel updates appear without lag; otherwise only (re)connection runs.
constexpr uint32_t kIdlePeriodMs    = 500;
constexpr uint32_t kFocusedPeriodMs = 40;
constexpr uint32_t kRetryStartMs    = 5000;
// Same default and environment override as the launcher, so one setting
// tunes every app on the device. mozc starts its server on the first key.
constexpr int kDefaultKeyTimeoutMs = 800;
constexpr int kFontSize            = 14;
constexpr int kPanelPadX           = 4;
constexpr int kCandidateGap        = 6;
constexpr int kCandidatePadX       = 3;

const lv_color_t kPanelBg     = lv_color_hex(0x16181D);
const lv_color_t kPanelBorder = lv_color_hex(0x3D7EFF);
const lv_color_t kText        = lv_color_hex(0xF2F2F2);
const lv_color_t kDim         = lv_color_hex(0x9AA0AA);
const lv_color_t kAccent      = lv_color_hex(0x3D7EFF);
const lv_color_t kBadgeDirect = lv_color_hex(0x444A55);

uint32_t monotonicMs()
{
    timespec now{};
    clock_gettime(CLOCK_MONOTONIC, &now);
    return static_cast<uint32_t>(now.tv_sec * 1000U + now.tv_nsec / 1000000U);
}

bool envDisabled(const char* name)
{
    const char* value = std::getenv(name);
    return value && (std::strcmp(value, "0") == 0 || std::strcmp(value, "off") == 0);
}

int envInt(const char* name, int fallback, int min, int max)
{
    const char* value = std::getenv(name);
    if (!value || !value[0]) return fallback;
    const int parsed = std::atoi(value);
    return parsed < min || parsed > max ? fallback : parsed;
}

// The launcher's "Japanese Input" switch, read once at start-up like the
// launcher's own external apps do.
bool readEnabledSetting()
{
    const char* home = std::getenv("HOME");
    const std::string path = std::string(home && home[0] ? home : "/root") + "/.config/cardputerzero/config.json";
    FILE* file             = std::fopen(path.c_str(), "rb");
    if (!file) return true;
    std::string text;
    char buffer[1024];
    size_t read = 0;
    while ((read = std::fread(buffer, 1, sizeof(buffer), file)) > 0 && text.size() < 256 * 1024)
        text.append(buffer, read);
    std::fclose(file);
    return ime_policy::enabledFromConfigJson(text, true);
}

std::string programName()
{
    if (program_invocation_short_name && program_invocation_short_name[0]) return program_invocation_short_name;
    return "Cap-LoRa-1262";
}

std::string encodeUtf8(uint32_t codepoint)
{
    std::string out;
    if (codepoint == 0 || codepoint > 0x10FFFFU || (codepoint >= 0xD800U && codepoint <= 0xDFFFU)) return out;
    if (codepoint < 0x80U) {
        out.push_back(static_cast<char>(codepoint));
    } else if (codepoint < 0x800U) {
        out.push_back(static_cast<char>(0xC0U | (codepoint >> 6)));
        out.push_back(static_cast<char>(0x80U | (codepoint & 0x3FU)));
    } else if (codepoint < 0x10000U) {
        out.push_back(static_cast<char>(0xE0U | (codepoint >> 12)));
        out.push_back(static_cast<char>(0x80U | ((codepoint >> 6) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (codepoint & 0x3FU)));
    } else {
        out.push_back(static_cast<char>(0xF0U | (codepoint >> 18)));
        out.push_back(static_cast<char>(0x80U | ((codepoint >> 12) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | ((codepoint >> 6) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (codepoint & 0x3FU)));
    }
    return out;
}

uint32_t fcitxStateFromModifiers(uint32_t modifiers)
{
    uint32_t state = 0;
    if (modifiers & kKeyModShift) state |= CP0_IME_KEYSTATE_SHIFT;
    if (modifiers & kKeyModCtrl) state |= CP0_IME_KEYSTATE_CTRL;
    return state;
}

}  // namespace

struct LoraIme::Impl {
    Callbacks callbacks;
    GMainContext* context = nullptr;
    Fcitx5Client client;
    lv_timer_t* timer      = nullptr;
    bool started           = false;
    uint32_t next_start_ms = 0;
    int key_timeout_ms     = kDefaultKeyTimeoutMs;
    bool available         = false;
    bool enabled           = true;
    bool text_active       = false;
    bool focused           = false;
    bool composing_im      = false;
    std::string badge_text = "A";
    PanelState panel;

    lv_obj_t* panel_obj     = nullptr;
    lv_obj_t* preedit_row   = nullptr;
    lv_obj_t* candidate_row = nullptr;
    lv_obj_t* badge         = nullptr;

    // ---------- panel drawing ----------

    static lv_obj_t* makeBox(lv_obj_t* parent)
    {
        lv_obj_t* obj = lv_obj_create(parent);
        lv_obj_remove_style_all(obj);
        lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
        return obj;
    }

    static lv_obj_t* makeText(lv_obj_t* parent, const std::string& text, lv_color_t color)
    {
        lv_obj_t* label = lv_label_create(parent);
        lv_obj_set_style_text_font(label, uiFont(kFontSize), 0);
        lv_obj_set_style_text_color(label, color, 0);
        lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_CLIP);
        lv_label_set_text(label, text.c_str());
        return label;
    }

    static int textWidth(const std::string& text)
    {
        lv_point_t size{};
        lv_text_get_size(&size, text.c_str(), uiFont(kFontSize), 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        return size.x;
    }

    // The screen (and lv_layer_top) may be torn down before stop().
    static void onUiDeleted(lv_event_t* event)
    {
        auto* self   = static_cast<Impl*>(lv_event_get_user_data(event));
        auto* target = static_cast<lv_obj_t*>(lv_event_get_target(event));
        if (!self) return;
        if (target == self->panel_obj) self->panel_obj = self->preedit_row = self->candidate_row = nullptr;
        if (target == self->badge) self->badge = nullptr;
    }

    void ensureUi()
    {
        if (panel_obj && badge) return;
        destroyUi();
        lv_obj_t* layer = lv_layer_top();

        panel_obj = makeBox(layer);
        lv_obj_set_width(panel_obj, lv_pct(100));
        lv_obj_set_height(panel_obj, LV_SIZE_CONTENT);
        lv_obj_align(panel_obj, LV_ALIGN_BOTTOM_MID, 0, 0);
        lv_obj_set_style_bg_color(panel_obj, kPanelBg, 0);
        lv_obj_set_style_bg_opa(panel_obj, LV_OPA_COVER, 0);
        lv_obj_set_style_border_side(panel_obj, LV_BORDER_SIDE_TOP, 0);
        lv_obj_set_style_border_width(panel_obj, 1, 0);
        lv_obj_set_style_border_color(panel_obj, kPanelBorder, 0);
        lv_obj_set_style_pad_hor(panel_obj, kPanelPadX, 0);
        lv_obj_set_style_pad_ver(panel_obj, 2, 0);
        lv_obj_set_style_pad_row(panel_obj, 1, 0);
        lv_obj_set_flex_flow(panel_obj, LV_FLEX_FLOW_COLUMN);

        preedit_row   = makeBox(panel_obj);
        candidate_row = makeBox(panel_obj);
        for (lv_obj_t* row : {preedit_row, candidate_row}) {
            lv_obj_set_width(row, lv_pct(100));
            lv_obj_set_height(row, LV_SIZE_CONTENT);
            lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        }
        lv_obj_set_style_pad_column(candidate_row, kCandidateGap, 0);

        // Top right: the send view keeps its action buttons along the bottom.
        badge = makeBox(layer);
        lv_obj_set_size(badge, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_opa(badge, LV_OPA_80, 0);
        lv_obj_set_style_radius(badge, 3, 0);
        lv_obj_set_style_pad_hor(badge, 3, 0);
        lv_obj_set_style_pad_ver(badge, 0, 0);
        lv_obj_t* badge_label = lv_label_create(badge);
        lv_obj_set_style_text_font(badge_label, uiFont(kFontSize), 0);
        lv_obj_set_style_text_color(badge_label, kText, 0);
        lv_label_set_text(badge_label, "");
        lv_obj_align(badge, LV_ALIGN_TOP_RIGHT, -2, 2);

        lv_obj_add_flag(panel_obj, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(badge, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_event_cb(panel_obj, onUiDeleted, LV_EVENT_DELETE, this);
        lv_obj_add_event_cb(badge, onUiDeleted, LV_EVENT_DELETE, this);
    }

    void destroyUi()
    {
        if (panel_obj) lv_obj_delete(panel_obj);  // onUiDeleted clears the handles
        if (badge) lv_obj_delete(badge);
        panel_obj = preedit_row = candidate_row = badge = nullptr;
    }

    void fillPreeditRow()
    {
        lv_obj_clean(preedit_row);
        bool any = false;
        for (const auto& segment : panel.aux_up) {
            if (segment.text.empty()) continue;
            makeText(preedit_row, segment.text, kDim);
            any = true;
        }
        for (const auto& segment : panel.preedit) {
            if (segment.text.empty()) continue;
            lv_obj_t* label = makeText(preedit_row, segment.text, kText);
            if (segment.format & CP0_IME_FORMAT_HIGHLIGHT) {
                lv_obj_set_style_bg_color(label, kAccent, 0);
                lv_obj_set_style_bg_opa(label, LV_OPA_COVER, 0);
            } else {
                lv_obj_set_style_text_decor(label, LV_TEXT_DECOR_UNDERLINE, 0);
            }
            any = true;
        }
        if (any)
            lv_obj_remove_flag(preedit_row, LV_OBJ_FLAG_HIDDEN);
        else
            lv_obj_add_flag(preedit_row, LV_OBJ_FLAG_HIDDEN);
    }

    static std::string candidateText(const Candidate& candidate)
    {
        std::string label = candidate.label;
        while (!label.empty() && label.back() == ' ') label.pop_back();
        return label.empty() ? candidate.text : label + candidate.text;
    }

    void fillCandidateRow()
    {
        lv_obj_clean(candidate_row);
        const auto& candidates = panel.candidates;
        std::string aux_down;
        for (const auto& segment : panel.aux_down) aux_down += segment.text;
        if (candidates.empty() && aux_down.empty()) {
            lv_obj_add_flag(candidate_row, LV_OBJ_FLAG_HIDDEN);
            return;
        }
        lv_obj_remove_flag(candidate_row, LV_OBJ_FLAG_HIDDEN);

        const int screen      = lv_display_get_horizontal_resolution(nullptr);
        const int arrow_width = textWidth(">") + kCandidateGap;
        const int max_width   = screen - 2 * kPanelPadX;

        std::vector<std::string> texts;
        std::vector<int> widths;
        for (const auto& candidate : candidates) {
            texts.push_back(candidateText(candidate));
            widths.push_back(textWidth(texts.back()) + 2 * kCandidatePadX);
        }
        int first = 0;
        int last  = -1;
        if (!candidates.empty()) {
            const int cursor = panel.candidate_cursor < 0 ? 0 : panel.candidate_cursor;
            cp0_ime_candidate_window(widths.data(), static_cast<int>(widths.size()), cursor,
                                     max_width - 2 * arrow_width, kCandidateGap, &first, &last);
        }
        const bool more_left  = panel.has_prev || first > 0;
        const bool more_right = panel.has_next || (last >= 0 && last + 1 < static_cast<int>(candidates.size()));

        if (more_left) makeText(candidate_row, "<", kDim);
        for (int i = first; i <= last; ++i) {
            lv_obj_t* label = makeText(candidate_row, texts[i], kText);
            lv_obj_set_style_pad_hor(label, kCandidatePadX, 0);
            lv_obj_set_style_radius(label, 2, 0);
            if (i == panel.candidate_cursor) {
                lv_obj_set_style_bg_color(label, kAccent, 0);
                lv_obj_set_style_bg_opa(label, LV_OPA_COVER, 0);
            }
        }
        if (more_right) makeText(candidate_row, ">", kDim);
        if (!aux_down.empty()) makeText(candidate_row, aux_down, kDim);
    }

    void render()
    {
        const bool show_panel = focused && !panel.empty();
        const bool show_badge = focused && !envDisabled("CP0_IME_BADGE");
        if (!show_panel && !show_badge && !panel_obj && !badge) return;
        ensureUi();
        if (show_panel) {
            fillPreeditRow();
            fillCandidateRow();
            lv_obj_remove_flag(panel_obj, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(panel_obj);
        } else {
            lv_obj_add_flag(panel_obj, LV_OBJ_FLAG_HIDDEN);
        }
        if (show_badge) {
            lv_label_set_text(lv_obj_get_child(badge, 0), badge_text.c_str());
            lv_obj_set_style_bg_color(badge, composing_im ? kAccent : kBadgeDirect, 0);
            lv_obj_remove_flag(badge, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(badge);
        } else {
            lv_obj_add_flag(badge, LV_OBJ_FLAG_HIDDEN);
        }
    }

    // ---------- focus ----------

    void setFocused(bool want)
    {
        if (focused == want) return;
        focused = want;
        if (want) {
            client.focus_in();
        } else {
            // Leaving the field (sent, cancelled, help opened) discards an
            // unfinished composition instead of committing it somewhere else.
            client.reset();
            client.focus_out();
            panel = PanelState{};
        }
        if (timer) lv_timer_set_period(timer, want ? kFocusedPeriodMs : kIdlePeriodMs);
        render();
    }

    void updateFocus() { setFocused(available && enabled && text_active); }

    // ---------- fcitx5 callbacks ----------

    void onCommit(const std::string& text)
    {
        // Never type into a view that has left text mode.
        if (focused && callbacks.commit) callbacks.commit(text);
    }

    void onForwardKey(uint32_t keysym, uint32_t state, bool release)
    {
        (void)state;
        if (!focused || release) return;
        const uint32_t key = ime_policy::appKeyForForwardedKeysym(keysym);
        if (key != 0) {
            if (callbacks.forward_key) callbacks.forward_key(key);
            return;
        }
        // Non-ASCII text handed back as a key: treat it as a commit.
        const std::string text = encodeUtf8(cp0_ime_codepoint_from_keysym(keysym));
        if (!text.empty()) onCommit(text);
    }

    void onCurrentIm(const CurrentInputMethod& im)
    {
        composing_im = ime_policy::isComposingInputMethod(im.unique_name);
        badge_text   = ime_policy::badgeForInputMethod(im.unique_name, im.name, im.language);
        render();
    }

    void onAvailability(bool ready)
    {
        available = ready;
        if (!ready) {
            focused      = false;
            composing_im = false;
            badge_text   = "A";
            panel        = PanelState{};
            render();
        }
        updateFocus();
    }

    void startClient()
    {
        started = true;
        Fcitx5Client::Callbacks client_callbacks;
        client_callbacks.commit = [this](const std::string& text) { onCommit(text); };
        client_callbacks.panel  = [this](const PanelState& state) {
            panel = state;
            render();
        };
        client_callbacks.current_im  = [this](const CurrentInputMethod& im) { onCurrentIm(im); };
        client_callbacks.forward_key = [this](uint32_t keysym, uint32_t state, bool release) {
            onForwardKey(keysym, state, release);
        };
        client_callbacks.availability = [this](bool ready) { onAvailability(ready); };
        if (!client.start(context, programName(), CP0_IME_CAP_CLIENT_SIDE_INPUT_PANEL, std::move(client_callbacks))) {
            started       = false;
            next_start_ms = monotonicMs() + kRetryStartMs;
        }
    }

    static void timerCb(lv_timer_t* timer)
    {
        auto* self = static_cast<Impl*>(lv_timer_get_user_data(timer));
        if (!self) return;
        if (!self->started && static_cast<int32_t>(monotonicMs() - self->next_start_ms) >= 0) self->startClient();
        while (g_main_context_iteration(self->context, FALSE)) {
        }
        self->updateFocus();
    }
};

LoraIme::LoraIme()  = default;
LoraIme::~LoraIme() { stop(); }

void LoraIme::start(Callbacks callbacks)
{
    if (impl_) return;
    if (envDisabled("CP0_IME")) {
        spdlog::info("Japanese input: disabled by CP0_IME");
        return;
    }
    impl_                 = std::make_unique<Impl>();
    impl_->callbacks      = std::move(callbacks);
    impl_->context        = g_main_context_new();
    impl_->enabled        = readEnabledSetting();
    impl_->key_timeout_ms = envInt("CP0_IME_KEY_TIMEOUT_MS", kDefaultKeyTimeoutMs, 50, 10000);
    impl_->next_start_ms  = monotonicMs();
    impl_->timer          = lv_timer_create(&Impl::timerCb, kIdlePeriodMs, impl_.get());
    if (impl_->timer) lv_timer_ready(impl_->timer);
    spdlog::info("Japanese input: {}", impl_->enabled ? "enabled (fcitx5)" : "disabled in launcher settings");
}

void LoraIme::stop()
{
    if (!impl_) return;
    if (impl_->timer) lv_timer_delete(impl_->timer);
    impl_->timer = nullptr;
    impl_->client.stop();
    impl_->destroyUi();
    g_main_context_unref(impl_->context);
    impl_.reset();
}

void LoraIme::setTextFocus(bool text_active)
{
    if (!impl_) return;
    impl_->text_active = text_active;
    impl_->updateFocus();
}

bool LoraIme::filterKey(uint16_t code, uint32_t key, bool pressed, uint32_t modifiers)
{
    if (!impl_ || !impl_->available || !impl_->enabled) return false;
    impl_->updateFocus();
    if (!impl_->focused) return false;

    const bool release     = !pressed;
    const uint32_t keysym  = cp0_ime_pick_keysym(code, ime_policy::textCodepointForKey(key), nullptr, 0,
                                                (modifiers & kKeyModShift) != 0);
    if (keysym == 0) return false;
    const uint32_t state = cp0_ime_state_for_key(keysym, fcitxStateFromModifiers(modifiers), release);
    const auto result    = impl_->client.process_key(keysym, code + CP0_IME_EVDEV_OFFSET, state, release,
                                                     monotonicMs(), impl_->key_timeout_ms);
    if (result == Fcitx5Client::KeyResult::TimedOut) {
        // The client is resyncing: hide the stale composition. Keys go
        // straight to the app, without waiting, until fcitx5 answers.
        spdlog::warn("Japanese input: fcitx5 did not answer within {} ms; bypassing it", impl_->key_timeout_ms);
        impl_->panel = PanelState{};
        impl_->render();
    }
    return result == Fcitx5Client::KeyResult::Handled;
}

bool LoraIme::composingMode() const
{
    return impl_ && impl_->available && impl_->enabled && impl_->composing_im;
}

bool LoraIme::supported() { return true; }

}  // namespace cap_gps
