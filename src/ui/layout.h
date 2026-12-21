#pragma once

#include "lvgl.h"

/* Layouts are written for a 412 px reference and scaled to the 240 px panel.
 * Convert lengths at layout time. LVGL and the touch driver use panel pixels. */
#define CHRONVS_LAYOUT_REFERENCE 412
#define CHRONVS_SCREEN_SIZE 240
#define CHRONVS_PX(value) (((value) * CHRONVS_SCREEN_SIZE + \
    ((value) < 0 ? -CHRONVS_LAYOUT_REFERENCE / 2 : CHRONVS_LAYOUT_REFERENCE / 2)) / \
    CHRONVS_LAYOUT_REFERENCE)
#define CHRONVS_FONT_12 (&lv_font_montserrat_8)
#define CHRONVS_FONT_14 (&lv_font_montserrat_10)
#define CHRONVS_FONT_16 (&lv_font_montserrat_10)
#define CHRONVS_FONT_18 (&lv_font_montserrat_12)
#define CHRONVS_FONT_20 (&lv_font_montserrat_12)
#define CHRONVS_FONT_24 (&lv_font_montserrat_14)
#define CHRONVS_FONT_48 (&lv_font_montserrat_28)
