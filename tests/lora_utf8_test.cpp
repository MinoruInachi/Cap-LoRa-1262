#include "models/lora_utf8.hpp"
#include "test_support.hpp"

#include <string_view>

int main()
{
    using namespace lora_utf8;
    constexpr std::string_view kJapanese = "a\xE6\x97\xA5\xE6\x9C\xAC";  // "a日本"

    CHECK(sequence_length(kJapanese, 0) == 1);
    CHECK(sequence_length(kJapanese, 1) == 3);
    CHECK(sequence_length(kJapanese, 2) == 0);                 // continuation byte
    CHECK(sequence_length("\xF0\x9F\x98\x80", 0) == 4);        // emoji
    CHECK(sequence_length("\xC0\xAF", 0) == 0);                // overlong '/'
    CHECK(sequence_length("\xE0\x80\xAF", 0) == 0);            // overlong
    CHECK(sequence_length("\xED\xA0\x80", 0) == 0);            // surrogate
    CHECK(sequence_length("\xF4\x90\x80\x80", 0) == 0);        // above U+10FFFF
    CHECK(sequence_length("\xE6\x97", 0) == 0);                // truncated

    CHECK(is_editable_text(kJapanese));
    CHECK(is_editable_text("hello, world"));
    CHECK(is_editable_text("\xE3\x80\x80"));                   // ideographic space
    CHECK(!is_editable_text("tab\there"));
    CHECK(!is_editable_text("line\nbreak"));
    CHECK(!is_editable_text("\x1d" "reply marker"));
    CHECK(!is_editable_text("\x7f"));
    CHECK(!is_editable_text("\xC2\x85"));                      // C1 NEL
    CHECK(!is_editable_text("\xE6\x97"));
    CHECK(!is_editable_text("\xFF"));

    CHECK(fitting_prefix(kJapanese, 10) == kJapanese.size());
    CHECK(fitting_prefix(kJapanese, 7) == 7);
    CHECK(fitting_prefix(kJapanese, 6) == 4);
    CHECK(fitting_prefix(kJapanese, 4) == 4);
    CHECK(fitting_prefix(kJapanese, 3) == 1);
    CHECK(fitting_prefix(kJapanese, 0) == 0);

    CHECK(previous_boundary(kJapanese, 7) == 4);
    CHECK(previous_boundary(kJapanese, 4) == 1);
    CHECK(previous_boundary(kJapanese, 1) == 0);
    CHECK(previous_boundary(kJapanese, 0) == 0);
    CHECK(next_boundary(kJapanese, 0) == 1);
    CHECK(next_boundary(kJapanese, 1) == 4);
    CHECK(next_boundary(kJapanese, 4) == 7);
    CHECK(next_boundary(kJapanese, 7) == 7);
    CHECK(clamp_to_boundary(kJapanese, 2) == 1);
    CHECK(clamp_to_boundary(kJapanese, 6) == 4);
    CHECK(clamp_to_boundary(kJapanese, 99) == 7);

    CHECK(letter_index(kJapanese, 0) == 0);
    CHECK(letter_index(kJapanese, 1) == 1);
    CHECK(letter_index(kJapanese, 4) == 2);
    CHECK(letter_index(kJapanese, 7) == 3);
    CHECK(byte_offset(kJapanese, 0) == 0);
    CHECK(byte_offset(kJapanese, 2) == 4);
    CHECK(byte_offset(kJapanese, 3) == 7);
    CHECK(byte_offset(kJapanese, 9) == 7);
    return 0;
}
