#pragma once

// UTF-8 helpers for the message editor. The editor stores byte offsets (the
// radio payload limit is in bytes) while LVGL labels address letters, and
// Japanese input commits multi-byte text, so every cursor move, erase and
// truncation must land on a code point boundary.

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace lora_utf8 {

constexpr bool is_continuation(unsigned char byte) { return (byte & 0xC0U) == 0x80U; }

// Length of the well-formed sequence starting at `index`, or 0 when it is
// malformed (overlong, surrogate, out of range or truncated).
constexpr std::size_t sequence_length(std::string_view text, std::size_t index)
{
    if (index >= text.size()) return 0;
    const auto lead = static_cast<unsigned char>(text[index]);
    std::size_t length = 0;
    uint32_t codepoint = 0;
    if (lead < 0x80U) return 1;
    if (lead >= 0xC2U && lead <= 0xDFU) {
        length = 2;
        codepoint = lead & 0x1FU;
    } else if (lead >= 0xE0U && lead <= 0xEFU) {
        length = 3;
        codepoint = lead & 0x0FU;
    } else if (lead >= 0xF0U && lead <= 0xF4U) {
        length = 4;
        codepoint = lead & 0x07U;
    } else {
        return 0;
    }
    if (text.size() - index < length) return 0;
    for (std::size_t offset = 1; offset < length; ++offset) {
        const auto byte = static_cast<unsigned char>(text[index + offset]);
        if (!is_continuation(byte)) return 0;
        codepoint = (codepoint << 6) | (byte & 0x3FU);
    }
    if ((length == 3 && codepoint < 0x800U) || (length == 4 && (codepoint < 0x10000U || codepoint > 0x10FFFFU)) ||
        (codepoint >= 0xD800U && codepoint <= 0xDFFFU))
        return 0;
    return length;
}

// Text the editor accepts: well-formed UTF-8 without control characters
// (C0, DEL and C1). The chat protocol uses 0x1D as its reply marker, so
// control bytes must never reach a message.
constexpr bool is_editable_text(std::string_view text)
{
    for (std::size_t index = 0; index < text.size();) {
        const std::size_t length = sequence_length(text, index);
        if (length == 0) return false;
        const auto lead = static_cast<unsigned char>(text[index]);
        if (length == 1 && (lead < 0x20U || lead == 0x7FU)) return false;
        if (length == 2 && lead == 0xC2U && static_cast<unsigned char>(text[index + 1]) < 0xA0U) return false;
        index += length;
    }
    return true;
}

// Largest prefix of `text` that fits in `max_bytes` without splitting a code point.
constexpr std::size_t fitting_prefix(std::string_view text, std::size_t max_bytes)
{
    if (text.size() <= max_bytes) return text.size();
    std::size_t end = max_bytes;
    while (end > 0 && is_continuation(static_cast<unsigned char>(text[end]))) --end;
    return end;
}

constexpr std::size_t previous_boundary(std::string_view text, std::size_t position)
{
    if (position > text.size()) position = text.size();
    if (position == 0) return 0;
    std::size_t index = position - 1;
    while (index > 0 && is_continuation(static_cast<unsigned char>(text[index]))) --index;
    return index;
}

constexpr std::size_t next_boundary(std::string_view text, std::size_t position)
{
    if (position >= text.size()) return text.size();
    std::size_t index = position + 1;
    while (index < text.size() && is_continuation(static_cast<unsigned char>(text[index]))) ++index;
    return index;
}

// Snaps a byte offset back onto the start of the code point containing it.
constexpr std::size_t clamp_to_boundary(std::string_view text, std::size_t position)
{
    if (position >= text.size()) return text.size();
    while (position > 0 && is_continuation(static_cast<unsigned char>(text[position]))) --position;
    return position;
}

// Byte offset -> letter index (as LVGL labels count them) and back.
constexpr uint32_t letter_index(std::string_view text, std::size_t byte_offset)
{
    uint32_t letters = 0;
    for (std::size_t index = 0; index < byte_offset && index < text.size(); index = next_boundary(text, index))
        ++letters;
    return letters;
}

constexpr std::size_t byte_offset(std::string_view text, uint32_t letter)
{
    std::size_t index = 0;
    for (uint32_t count = 0; count < letter && index < text.size(); ++count) index = next_boundary(text, index);
    return index;
}

}  // namespace lora_utf8
