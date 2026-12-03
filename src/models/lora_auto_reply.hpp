#pragma once

// Auto-reply: answer received messages without user action, either with the
// signal quality of the received frame (range testing) or with a fixed away
// text. Pure decisions live here so they can be tested without a radio.
//
// Every auto-reply starts with kPrefix. Devices never auto-reply to a message
// that carries it, so two devices with auto-reply on cannot answer each other
// forever. The prefix is plain text, so versions without auto-reply simply
// show it.

#include "models/lora_chat_protocol.hpp"
#include "models/lora_utf8.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

namespace lora_auto_reply {

enum class Mode : uint8_t { OFF, SIGNAL, AWAY };

inline constexpr std::string_view kPrefix = "[Auto] ";
// Auto-replies quote the received message, so they get the reply budget.
inline constexpr std::size_t kMaxAwayTextBytes = lora_chat_protocol::kMaxReplyMessageBytes - kPrefix.size();
inline constexpr std::string_view kDefaultAwayText = "I'm away right now.";

// A random wait before answering: every device that hears a message would
// otherwise transmit at the same moment and collide.
inline constexpr uint32_t kMinDelayMs = 500;
inline constexpr uint32_t kMaxDelayMs = 2500;
// At most one auto-reply in this interval, whatever the sender. A busy
// channel then costs a bounded share of the duty cycle.
inline constexpr uint32_t kMinIntervalMs = 5000;
// Away mode answers each sender once in this period; the signal test answers
// every message, since each one is a new measurement.
inline constexpr uint32_t kAwayCooldownMs = 10U * 60U * 1000U;
// A reply that could not start in this time (radio busy) is dropped.
inline constexpr uint32_t kGiveUpMs = 10000;

constexpr Mode next_mode(Mode mode)
{
    return mode == Mode::OFF ? Mode::SIGNAL : mode == Mode::SIGNAL ? Mode::AWAY : Mode::OFF;
}

constexpr std::string_view mode_name(Mode mode)
{
    return mode == Mode::SIGNAL ? "signal" : mode == Mode::AWAY ? "away" : "off";
}

constexpr std::string_view mode_label(Mode mode)
{
    return mode == Mode::SIGNAL ? "Signal test" : mode == Mode::AWAY ? "Away message" : "Off";
}

constexpr bool is_auto_reply(std::string_view message)
{
    return message.substr(0, kPrefix.size()) == kPrefix;
}

constexpr bool valid_away_text(std::string_view text)
{
    return !text.empty() && text.size() <= kMaxAwayTextBytes && lora_utf8::is_editable_text(text) &&
           text.find_first_not_of(' ') != std::string_view::npos;
}

inline std::string signal_reply(float rssi, float snr)
{
    char text[64];
    std::snprintf(text, sizeof(text), "RSSI %.0f dBm, SNR %.1f dB", static_cast<double>(rssi),
                  static_cast<double>(snr));
    return std::string(kPrefix) + text;
}

inline std::string away_reply(std::string_view away_text)
{
    return std::string(kPrefix) + std::string(valid_away_text(away_text) ? away_text : kDefaultAwayText);
}

// Remembers recent auto-replies to enforce the interval and the per-sender
// cooldown. Times are a wrapping millisecond tick (lv_tick_get()).
class Limiter {
public:
    bool should_reply(Mode mode, std::string_view message, std::string_view sender, uint32_t now_ms) const
    {
        if (mode == Mode::OFF || message.empty() || is_auto_reply(message)) return false;
        if (replied_ && now_ms - last_reply_ms_ < kMinIntervalMs) return false;
        if (mode == Mode::AWAY) {
            for (const auto& entry : senders_) {
                if (entry.used && entry.name == sender && now_ms - entry.reply_ms < kAwayCooldownMs) return false;
            }
        }
        return true;
    }

    void record(std::string_view sender, uint32_t now_ms)
    {
        replied_       = true;
        last_reply_ms_ = now_ms;
        Sender* slot   = nullptr;
        for (auto& entry : senders_) {
            if (entry.used && entry.name == sender) slot = &entry;
        }
        // Reuse the oldest slot; the table only needs to cover the cooldown.
        for (auto& entry : senders_) {
            if (slot) break;
            if (!entry.used) slot = &entry;
        }
        if (!slot) {
            slot = &senders_[0];
            for (auto& entry : senders_) {
                if (now_ms - entry.reply_ms > now_ms - slot->reply_ms) slot = &entry;
            }
        }
        slot->used     = true;
        slot->name     = std::string(sender);
        slot->reply_ms = now_ms;
    }

    void reset() { *this = Limiter{}; }

private:
    struct Sender {
        bool used = false;
        std::string name;
        uint32_t reply_ms = 0;
    };
    bool replied_           = false;
    uint32_t last_reply_ms_ = 0;
    std::array<Sender, 16> senders_{};
};

struct Preferences {
    Mode mode = Mode::OFF;
    std::string away_text{kDefaultAwayText};
};

// "mode=<off|signal|away>" and "away=<text>" lines; unknown or invalid
// values keep their defaults.
inline Preferences parse_preferences(std::string_view contents)
{
    Preferences preferences;
    while (!contents.empty()) {
        const std::size_t end      = contents.find('\n');
        const std::string_view line = contents.substr(0, end);
        contents.remove_prefix(end == std::string_view::npos ? contents.size() : end + 1);
        if (line.substr(0, 5) == "mode=") {
            const std::string_view value = line.substr(5);
            if (value == "signal") preferences.mode = Mode::SIGNAL;
            if (value == "away") preferences.mode = Mode::AWAY;
            if (value == "off") preferences.mode = Mode::OFF;
        } else if (line.substr(0, 5) == "away=" && valid_away_text(line.substr(5))) {
            preferences.away_text = std::string(line.substr(5));
        }
    }
    return preferences;
}

inline std::string format_preferences(const Preferences& preferences)
{
    std::string contents = "mode=" + std::string(mode_name(preferences.mode)) + "\n";
    if (valid_away_text(preferences.away_text)) contents += "away=" + preferences.away_text + "\n";
    return contents;
}

}  // namespace lora_auto_reply
