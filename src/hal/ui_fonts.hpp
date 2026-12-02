#pragma once

#include <lvgl.h>

namespace cap_gps {

// Montserrat sizes the views use. Each returned font keeps Montserrat for
// Latin text and falls back to a CJK FreeType font for everything else
// (Japanese messages and input), so existing layouts are unchanged.
// Without FreeType or a CJK font file the plain Montserrat font is returned.
void initUiFonts();
void shutdownUiFonts();
const lv_font_t* uiFont(int size);
bool uiFontsHaveCjk();

}  // namespace cap_gps
