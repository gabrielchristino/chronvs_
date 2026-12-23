#pragma once
#include "ui/layout.h"

#define CHRONVS_UI_PANEL 0x26302B
/* Controls, list discs and launcher icons; accent on it about 3.6:1, text 5.9:1. */
#define CHRONVS_UI_SURFACE 0x55634F
#define CHRONVS_UI_SURFACE_PRESSED 0x6B7A66
#define CHRONVS_UI_TEXT 0xF2F2E9
#define CHRONVS_UI_TEXT_DIM 0xB7C0B5
#define CHRONVS_UI_ACCENT 0xF2B84B
#define CHRONVS_UI_OUTLINE 0x59665D
#define CHRONVS_UI_CONTROL_FONT CHRONVS_FONT_20
#define CHRONVS_UI_CIRCLE_SIZE 70
#define CHRONVS_UI_ACTION_HEIGHT 54
#define CHRONVS_UI_ACTION_WIDTH 140
#define CHRONVS_UI_PAIR_WIDTH 120

extern const lv_point_t chronvs_ui_hex_offsets[7];
/* The ring around a centred 2-3-2 (offsets from its centre, 412 px
 * reference): the six slots one step out that fit inside the round glass. */
enum {
    CHRONVS_UI_RING_TOP, CHRONVS_UI_RING_UPPER_RIGHT, CHRONVS_UI_RING_LOWER_RIGHT,
    CHRONVS_UI_RING_BOTTOM, CHRONVS_UI_RING_LOWER_LEFT, CHRONVS_UI_RING_UPPER_LEFT,
};
extern const lv_point_t chronvs_ui_hex_ring_offsets[6];
/* Apply to a new control BEFORE setting geometry; removes the theme defaults. */
void chronvs_ui_style_control(lv_obj_t *button, bool outline);
void chronvs_ui_style_arc(lv_obj_t *arc);
