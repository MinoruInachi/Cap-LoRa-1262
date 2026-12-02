#include "hal/ui_fonts.hpp"

#include <spdlog/spdlog.h>

#include <array>
#include <cstdlib>
#include <string>
#include <unistd.h>

namespace cap_gps {
namespace {

struct UiFont {
    int size;
    const lv_font_t* base;
    lv_font_t font;            // Copy of `base` whose fallback points at `cjk`.
    lv_font_t* cjk = nullptr;  // Owned FreeType font, or nullptr.
};

std::array<UiFont, 4> g_fonts{{
    {10, &lv_font_montserrat_10, lv_font_montserrat_10},
    {12, &lv_font_montserrat_12, lv_font_montserrat_12},
    {14, &lv_font_montserrat_14, lv_font_montserrat_14},
    {18, &lv_font_montserrat_18, lv_font_montserrat_18},
}};
bool g_initialized = false;
bool g_have_cjk    = false;

#if LV_USE_FREETYPE
// The APPLaunch package ships Noto Sans CJK for its own Japanese input, so
// the app reuses it instead of carrying a 19 MB font in its own package.
std::string findCjkFontPath()
{
    const char* candidates[] = {
        std::getenv("CAP_LORA_CJK_FONT"),
        "/usr/share/APPLaunch/share/font/NotoSansCJK-Regular.ttc",
        "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
        "/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc",
    };
    for (const char* path : candidates) {
        if (path && path[0] != '\0' && ::access(path, R_OK) == 0) return path;
    }
    return {};
}
#endif

}  // namespace

void initUiFonts()
{
    if (g_initialized) return;
    g_initialized = true;
#if LV_USE_FREETYPE
    const std::string path = findCjkFontPath();
    if (path.empty()) {
        spdlog::warn("UI fonts: no CJK font found; Japanese text shows as boxes (set CAP_LORA_CJK_FONT)");
        return;
    }
    for (auto& entry : g_fonts) {
        entry.cjk = lv_freetype_font_create(path.c_str(), LV_FREETYPE_FONT_RENDER_MODE_BITMAP,
                                            static_cast<uint32_t>(entry.size), LV_FREETYPE_FONT_STYLE_NORMAL);
        if (!entry.cjk) {
            spdlog::warn("UI fonts: failed to load {} at {} px", path, entry.size);
            continue;
        }
        entry.font.fallback = entry.cjk;
        g_have_cjk          = true;
    }
    if (g_have_cjk) spdlog::info("UI fonts: CJK fallback {}", path);
#endif
}

void shutdownUiFonts()
{
    if (!g_initialized) return;
    for (auto& entry : g_fonts) {
        entry.font.fallback = nullptr;
#if LV_USE_FREETYPE
        if (entry.cjk) lv_freetype_font_delete(entry.cjk);
#endif
        entry.cjk = nullptr;
    }
    g_have_cjk    = false;
    g_initialized = false;
}

const lv_font_t* uiFont(int size)
{
    for (auto& entry : g_fonts) {
        if (entry.size == size) return g_initialized ? &entry.font : entry.base;
    }
    return LV_FONT_DEFAULT;
}

bool uiFontsHaveCjk()
{
    return g_have_cjk;
}

}  // namespace cap_gps
