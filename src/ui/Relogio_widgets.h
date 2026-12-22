#pragma once
#include "lvgl.h"
#include "ui/control_style.h"

/* Shared constructors for screens, labels and controls. Every measure is in
 * the 412 px reference layout and converted with CHRONVS_PX(); x is an
 * offset from the horizontal center, y from the top. Buttons send
 * LV_EVENT_CLICKED to callback with value as user data, and let events
 * bubble so the swipe helpers (ui/app_input.h) see them. */

/* Label centered horizontally, top at y. */
lv_obj_t *chronvs_Relogio_label(lv_obj_t *parent, const char *text, int y, const lv_font_t *font);
/* Centered text box of a reference width (412 px layout), top at y.
 * LV_LABEL_LONG_DOT also fixes the height to one line, so long text ends in
 * "..."; LV_LABEL_LONG_CLIP cuts it; LV_LABEL_LONG_WRAP grows downward. */
lv_obj_t *chronvs_Relogio_text(lv_obj_t *parent, const char *text, int y, int width,
                               const lv_font_t *font, lv_label_long_mode_t mode);
/* Filled control of any size; for list rows with their own measures. */
lv_obj_t *chronvs_Relogio_button(lv_obj_t *parent, const char *text, int x, int y,
                             int width, int height, lv_event_cb_t callback, intptr_t value);
/* Full-size opaque panel (app screens, pages, overlays), not scrollable. */
void chronvs_Relogio_surface(lv_obj_t *obj);
/* 70 px option circle at slot index 0..6 of the 2-3-2 layout whose first
 * row starts at top; NULL for another index. */
lv_obj_t *chronvs_Relogio_circle(lv_obj_t *parent, const char *text, unsigned index,
                             int top, lv_event_cb_t callback, intptr_t value);
/* 54 px tall text action (Criar, Excluir...); outline for the secondary one. */
lv_obj_t *chronvs_Relogio_action(lv_obj_t *parent, const char *text, int x, int y,
                             int width, bool outline, lv_event_cb_t callback, intptr_t value);
