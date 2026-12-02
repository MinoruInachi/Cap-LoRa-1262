// End-to-end test of the fcitx5 bridge (LoraIme) against the launcher's mock
// fcitx5 server. Run on a private session bus:
//   dbus-run-session -- cap_lora_ime_tests <mock_fcitx5_server>

#include "hal/ui_fonts.hpp"
#include "input/gps_keypad.hpp"
#include "input/lora_ime.hpp"
#include "test_support.hpp"

#include <gio/gio.h>
#include <linux/input.h>
#include <lvgl.h>
#include <unistd.h>

#include <string>
#include <vector>

namespace {

std::vector<std::string> g_commits;
std::vector<uint32_t> g_forwarded;
lv_color_t g_frame[320 * 20];

void flushCb(lv_display_t* display, const lv_area_t*, uint8_t*)
{
    lv_display_flush_ready(display);
}

template <typename Predicate>
bool pumpUntil(Predicate predicate, int timeout_ms = 3000)
{
    for (int waited = 0; waited < timeout_ms; waited += 5) {
        lv_tick_inc(5);
        lv_timer_handler();
        if (predicate()) return true;
        usleep(5000);
    }
    return predicate();
}

void pumpFor(int ms)
{
    (void)pumpUntil([] { return false; }, ms);
}

GSubprocess* spawnServer(const char* path)
{
    GError* error         = nullptr;
    const std::string log = std::string(g_get_tmp_dir()) + "/cap_lora_mock_fcitx5.log";
    GSubprocess* process =
        g_subprocess_new(G_SUBPROCESS_FLAGS_STDOUT_PIPE, &error, path, log.c_str(), nullptr);
    CHECK(process);
    GDataInputStream* out = g_data_input_stream_new(g_subprocess_get_stdout_pipe(process));
    char* line            = g_data_input_stream_read_line(out, nullptr, nullptr, &error);
    CHECK(line && std::string(line) == "ready");
    g_free(line);
    g_object_unref(out);
    return process;
}

// Press and release, as the keypad delivers them. Returns whether the press
// was consumed by the input method.
bool tap(cap_gps::LoraIme& ime, uint16_t code, uint32_t key, uint32_t modifiers = 0)
{
    const bool consumed = ime.filterKey(code, key, true, modifiers);
    (void)ime.filterKey(code, key, false, modifiers);
    return consumed;
}

bool panelShown()
{
    lv_obj_t* layer = lv_layer_top();
    for (uint32_t i = 0; i < lv_obj_get_child_count(layer); ++i) {
        lv_obj_t* child = lv_obj_get_child(layer, static_cast<int32_t>(i));
        // The badge has one label; the panel has the pre-edit and candidate rows.
        if (lv_obj_get_child_count(child) == 2 && !lv_obj_has_flag(child, LV_OBJ_FLAG_HIDDEN)) return true;
    }
    return false;
}

}  // namespace

int main(int argc, char** argv)
{
    CHECK(argc == 2);
    CHECK(cap_gps::LoraIme::supported());
    GSubprocess* server = spawnServer(argv[1]);

    lv_init();
    lv_display_t* display = lv_display_create(320, 170);
    lv_display_set_buffers(display, g_frame, nullptr, sizeof(g_frame), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(display, flushCb);
    cap_gps::initUiFonts();

    cap_gps::LoraIme ime;
    ime.start({[](const std::string& text) { g_commits.push_back(text); },
               [](uint32_t key) { g_forwarded.push_back(key); }});

    // No text field: keys belong to the app even once fcitx5 is connected.
    pumpFor(200);
    CHECK(!ime.filterKey(KEY_A, 'a', true, 0));

    // Ctrl+Space reaches fcitx5 only while a text field has focus.
    ime.setTextFocus(true);
    CHECK(pumpUntil([&] { return tap(ime, KEY_SPACE, ' ', cap_gps::kKeyModCtrl); }));
    CHECK(pumpUntil([&] { return ime.composingMode(); }));

    // nihongo -> にほんご, Space converts to 日本語, Enter commits it.
    const struct {
        uint16_t code;
        char key;
    } romaji[] = {{KEY_N, 'n'}, {KEY_I, 'i'}, {KEY_H, 'h'}, {KEY_O, 'o'},
                  {KEY_N, 'n'}, {KEY_G, 'g'}, {KEY_O, 'o'}};
    for (const auto& entry : romaji) CHECK(tap(ime, entry.code, static_cast<uint32_t>(entry.key)));
    CHECK(pumpUntil([] { return panelShown(); }));
    CHECK(tap(ime, KEY_SPACE, ' '));
    CHECK(tap(ime, KEY_ENTER, LV_KEY_ENTER));
    CHECK(pumpUntil([] { return !g_commits.empty(); }));
    CHECK(g_commits.size() == 1 && g_commits[0] == "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E");  // 日本語
    CHECK(pumpUntil([] { return !panelShown(); }));

    // With nothing composed, Enter and Backspace stay with the app (send, erase).
    CHECK(!tap(ime, KEY_ENTER, LV_KEY_ENTER));
    CHECK(!tap(ime, KEY_BACKSPACE, LV_KEY_BACKSPACE));

    // Punctuation commits directly.
    CHECK(tap(ime, KEY_DOT, '.'));
    CHECK(pumpUntil([] { return g_commits.size() == 2; }));
    CHECK(g_commits[1] == "\xE3\x80\x82");  // 。

    // Leaving the editor drops an unfinished composition instead of committing it.
    CHECK(tap(ime, KEY_K, 'k'));
    CHECK(tap(ime, KEY_A, 'a'));
    ime.setTextFocus(false);
    CHECK(!ime.filterKey(KEY_A, 'a', true, 0));
    pumpFor(200);
    CHECK(g_commits.size() == 2);
    CHECK(!panelShown());

    // Back in the editor, Ctrl+Space returns to direct input: letters pass through.
    ime.setTextFocus(true);
    CHECK(pumpUntil([&] { return tap(ime, KEY_SPACE, ' ', cap_gps::kKeyModCtrl); }));
    CHECK(pumpUntil([&] { return !ime.composingMode(); }));
    CHECK(!tap(ime, KEY_A, 'a'));

    ime.stop();
    // After stop every key passes through.
    CHECK(!ime.filterKey(KEY_A, 'a', true, 0));
    cap_gps::shutdownUiFonts();
    lv_display_delete(display);
    lv_deinit();

    g_subprocess_force_exit(server);
    g_subprocess_wait(server, nullptr, nullptr);
    g_object_unref(server);
    return 0;
}
