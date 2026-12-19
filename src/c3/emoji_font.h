#pragma once

#include <stdint.h>
#include "lvgl.h"

/* Colour emoji for the C3 (scripts/generate_emoji_font.py). The Notas font
 * falls back to this font, and it falls back to Montserrat 12. Emoji outside
 * the set are drawn as a dim outline. Requires LV_USE_IMGFONT for drawing. */
#define CHRONVS_EMOJI_COUNT 52

extern const lv_font_t chronvs_emoji_font;
/* Keyboard panel order; 0 / NULL when out of range. */
uint32_t chronvs_emoji_code(unsigned index);
const lv_img_dsc_t *chronvs_emoji_picker_image(unsigned index);
