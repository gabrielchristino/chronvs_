#pragma once
#include "lvgl.h"
#include "ui/control_style.h"

lv_obj_t *chronvs_Relogio_label(lv_obj_t *parent, const char *text, int y, const lv_font_t *font);
/* Centered text box of a reference width (412 px layout), top at y.
 * LV_LABEL_LONG_DOT also fixes the height to one line, so long text ends in
 * "..."; LV_LABEL_LONG_CLIP cuts it; LV_LABEL_LONG_WRAP grows downward. */
lv_obj_t *chronvs_Relogio_text(lv_obj_t *parent, const char *text, int y, int width,
                               const lv_font_t *font, lv_label_long_mode_t mode);
lv_obj_t *chronvs_Relogio_button(lv_obj_t *parent, const char *text, int x, int y,
                             int width, int height, lv_event_cb_t callback, intptr_t value);
void chronvs_Relogio_surface(lv_obj_t *obj);
lv_obj_t *chronvs_Relogio_circle(lv_obj_t *parent, const char *text, unsigned index,
                             int top, lv_event_cb_t callback, intptr_t value);
lv_obj_t *chronvs_Relogio_action(lv_obj_t *parent, const char *text, int x, int y,
                             int width, bool outline, lv_event_cb_t callback, intptr_t value);
