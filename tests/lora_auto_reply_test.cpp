#include "models/lora_auto_reply.hpp"
#include "test_support.hpp"

#include <string>

int main()
{
    using namespace lora_auto_reply;

    CHECK(next_mode(Mode::OFF) == Mode::SIGNAL);
    CHECK(next_mode(Mode::SIGNAL) == Mode::AWAY);
    CHECK(next_mode(Mode::AWAY) == Mode::OFF);
    CHECK(mode_name(Mode::SIGNAL) == "signal");

    // Replies are marked, and marked messages are never answered.
    const std::string signal = signal_reply(-87.4f, 6.5f);
    CHECK(signal == "[Auto] RSSI -87 dBm, SNR 6.5 dB");
    CHECK(is_auto_reply(signal));
    CHECK(!is_auto_reply("hello"));
    CHECK(!is_auto_reply("[Auto]"));  // the prefix includes the space
    CHECK(away_reply("Back at 5") == "[Auto] Back at 5");
    CHECK(away_reply("") == "[Auto] I'm away right now.");

    // Every reply fits the reply budget of the protocol.
    CHECK(kMaxAwayTextBytes + kPrefix.size() == lora_chat_protocol::kMaxReplyMessageBytes);
    CHECK(signal_reply(-148.0f, -20.5f).size() <= lora_chat_protocol::kMaxReplyMessageBytes);
    const std::string longest(kMaxAwayTextBytes, 'x');
    CHECK(valid_away_text(longest));
    CHECK(!valid_away_text(longest + "x"));
    CHECK(away_reply(longest).size() == lora_chat_protocol::kMaxReplyMessageBytes);
    CHECK(!lora_chat_protocol::encode(away_reply(longest), "LoRaUser10", "quoted").empty());
    CHECK(valid_away_text("\xE7\x95\x99\xE5\xAE\x88\xE3\x81\xA7\xE3\x81\x99"));  // 留守です
    CHECK(!valid_away_text(""));
    CHECK(!valid_away_text("   "));
    CHECK(!valid_away_text("two\nlines"));

    Limiter limiter;
    CHECK(!limiter.should_reply(Mode::OFF, "hi", "alice", 1000));
    CHECK(!limiter.should_reply(Mode::SIGNAL, "", "alice", 1000));
    CHECK(!limiter.should_reply(Mode::SIGNAL, "[Auto] RSSI -80 dBm, SNR 9.0 dB", "bob", 1000));
    CHECK(limiter.should_reply(Mode::SIGNAL, "ping", "alice", 1000));
    limiter.record("alice", 1000);
    // Global interval, whoever sends.
    CHECK(!limiter.should_reply(Mode::SIGNAL, "ping", "alice", 1000 + kMinIntervalMs - 1));
    CHECK(!limiter.should_reply(Mode::SIGNAL, "ping", "bob", 1000 + kMinIntervalMs - 1));
    // The signal test answers the same sender again after the interval.
    CHECK(limiter.should_reply(Mode::SIGNAL, "ping", "alice", 1000 + kMinIntervalMs));
    // Away mode answers each sender once per cooldown.
    CHECK(!limiter.should_reply(Mode::AWAY, "hello", "alice", 1000 + kMinIntervalMs));
    CHECK(limiter.should_reply(Mode::AWAY, "hello", "bob", 1000 + kMinIntervalMs));
    CHECK(limiter.should_reply(Mode::AWAY, "hello", "alice", 1000 + kAwayCooldownMs));
    // The tick wraps around without breaking the interval.
    Limiter wrapping;
    wrapping.record("alice", 0xFFFFFF00U);
    CHECK(!wrapping.should_reply(Mode::SIGNAL, "ping", "bob", 0x00000010U));
    CHECK(wrapping.should_reply(Mode::SIGNAL, "ping", "bob", 0xFFFFFF00U + kMinIntervalMs));
    // More senders than slots: the oldest is forgotten first.
    Limiter crowded;
    for (uint32_t i = 0; i < 20; ++i) crowded.record("user" + std::to_string(i), 100000 + i * kMinIntervalMs);
    const uint32_t later = 100000 + 20 * kMinIntervalMs;
    CHECK(crowded.should_reply(Mode::AWAY, "hello", "user0", later));
    CHECK(!crowded.should_reply(Mode::AWAY, "hello", "user19", later));
    crowded.reset();
    CHECK(crowded.should_reply(Mode::AWAY, "hello", "user19", later));

    const Preferences defaults = parse_preferences("");
    CHECK(defaults.mode == Mode::OFF && defaults.away_text == kDefaultAwayText);
    const Preferences parsed = parse_preferences("mode=away\naway=\xE7\x95\x99\xE5\xAE\x88\n");
    CHECK(parsed.mode == Mode::AWAY && parsed.away_text == "\xE7\x95\x99\xE5\xAE\x88");
    CHECK(parse_preferences("mode=signal\n").mode == Mode::SIGNAL);
    CHECK(parse_preferences("mode=loud\naway=\n").mode == Mode::OFF);
    CHECK(parse_preferences("away=" + std::string(kMaxAwayTextBytes + 1, 'x')).away_text == kDefaultAwayText);
    CHECK(parse_preferences(format_preferences(parsed)).away_text == parsed.away_text);
    CHECK(parse_preferences(format_preferences(parsed)).mode == Mode::AWAY);
    return 0;
}
