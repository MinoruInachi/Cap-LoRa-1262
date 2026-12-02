#include "input/ime_policy.hpp"
#include "test_support.hpp"

int main()
{
    using namespace cap_gps::ime_policy;

    CHECK(appKeyForForwardedKeysym(kXkReturn) == LV_KEY_ENTER);
    CHECK(appKeyForForwardedKeysym(kXkKpEnter) == LV_KEY_ENTER);
    CHECK(appKeyForForwardedKeysym(kXkBackSpace) == LV_KEY_BACKSPACE);
    CHECK(appKeyForForwardedKeysym(kXkDelete) == LV_KEY_DEL);
    CHECK(appKeyForForwardedKeysym(kXkEscape) == LV_KEY_ESC);
    CHECK(appKeyForForwardedKeysym(kXkLeft) == LV_KEY_LEFT);
    CHECK(appKeyForForwardedKeysym(kXkRight) == LV_KEY_RIGHT);
    CHECK(appKeyForForwardedKeysym(kXkUp) == LV_KEY_UP);
    CHECK(appKeyForForwardedKeysym(kXkDown) == LV_KEY_DOWN);
    CHECK(appKeyForForwardedKeysym(kXkHome) == LV_KEY_HOME);
    CHECK(appKeyForForwardedKeysym(kXkEnd) == LV_KEY_END);
    CHECK(appKeyForForwardedKeysym(kXkTab) == LV_KEY_NEXT);
    CHECK(appKeyForForwardedKeysym('a') == 'a');
    CHECK(appKeyForForwardedKeysym(' ') == ' ');
    CHECK(appKeyForForwardedKeysym(0x01003042) == 0);  // あ arrives as a commit instead
    CHECK(appKeyForForwardedKeysym(0xffe3) == 0);      // Control_L

    CHECK(textCodepointForKey('k') == 'k');
    CHECK(textCodepointForKey('~') == '~');
    CHECK(textCodepointForKey(LV_KEY_ENTER) == 0);
    CHECK(textCodepointForKey(LV_KEY_NEXT) == 0);
    CHECK(textCodepointForKey(0x110000) == 0);  // KeyCommand::Copy

    CHECK(enabledFromConfigJson("", true));
    CHECK(!enabledFromConfigJson("", false));
    CHECK(!enabledFromConfigJson("{\"ime_enabled\": 0}", true));
    CHECK(!enabledFromConfigJson("{\"brightness\":80,\"ime_enabled\":\"0\"}", true));
    CHECK(!enabledFromConfigJson("{\n  \"ime_enabled\" : false\n}", true));
    CHECK(enabledFromConfigJson("{\"ime_enabled\":1}", false));
    CHECK(enabledFromConfigJson("{\"ime_enabled\":\"true\"}", false));
    CHECK(enabledFromConfigJson("{\"ime_enabled\":\"maybe\"}", true));
    CHECK(!enabledFromConfigJson("{\"ime_enabled\":\"maybe\"}", false));
    CHECK(enabledFromConfigJson("{\"other_ime_enabled_key\":0}", true));

    CHECK(badgeForInputMethod("keyboard-us", "Keyboard - English (US)", "en") == "A");
    CHECK(badgeForInputMethod("", "", "") == "A");
    CHECK(badgeForInputMethod("mozc", "Mozc", "ja") == "\xE3\x81\x82");
    CHECK(badgeForInputMethod("anthy", "Anthy", "ja") == "\xE3\x81\x82");
    CHECK(badgeForInputMethod("pinyin", "Pinyin", "zh_CN") == "Pin");
    CHECK(isComposingInputMethod("mozc"));
    CHECK(isComposingInputMethod("skk"));
    CHECK(!isComposingInputMethod("keyboard-us"));
    CHECK(!isComposingInputMethod(""));
    return 0;
}
