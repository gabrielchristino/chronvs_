#include "ui/Relogio_widgets.h"

void chronvs_Relogio_surface(lv_obj_t *obj) {
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_color(obj, lv_color_hex(CHRONVS_UI_PANEL), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(obj, lv_color_hex(CHRONVS_UI_TEXT), 0);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(obj, LV_OBJ_FLAG_EVENT_BUBBLE);
}
lv_obj_t *chronvs_Relogio_label(lv_obj_t *parent, const char *text, int y, const lv_font_t *font) {
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_align(label, LV_ALIGN_TOP_MID, 0, CHRONVS_PX(y));
    return label;
}
lv_obj_t *chronvs_Relogio_text(lv_obj_t *parent, const char *text, int y, int width,
                               const lv_font_t *font, lv_label_long_mode_t mode) {
    lv_obj_t *label = chronvs_Relogio_label(parent, text, y, font);
    lv_obj_set_width(label, CHRONVS_PX(width));
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    /* LONG_DOT needs a fixed height to truncate. */
    if (mode == LV_LABEL_LONG_DOT) lv_obj_set_height(label, lv_font_get_line_height(font));
    lv_label_set_long_mode(label, mode);
    return label;
}
static lv_obj_t *create_button(lv_obj_t *parent, const char *text, int x, int y,
                               int width, int height, lv_event_cb_t callback, intptr_t value,
                               bool outline) {
    lv_obj_t *button = lv_btn_create(parent);
    chronvs_ui_style_control(button, outline);
    lv_obj_set_size(button, CHRONVS_PX(width), CHRONVS_PX(height));
    lv_obj_align(button, LV_ALIGN_TOP_MID, CHRONVS_PX(x), CHRONVS_PX(y));
    lv_obj_add_flag(button, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, (void *)value);
    lv_obj_t *label = lv_label_create(button);
    lv_obj_set_style_text_font(label, CHRONVS_UI_CONTROL_FONT, 0);
    lv_label_set_text(label, text);
    lv_obj_center(label);
    return button;
}

lv_obj_t *chronvs_Relogio_button(lv_obj_t *parent, const char *text, int x, int y,
                             int width, int height, lv_event_cb_t callback, intptr_t value) {
    return create_button(parent, text, x, y, width, height, callback, value, false);
}

lv_obj_t *chronvs_Relogio_circle(lv_obj_t *parent, const char *text, unsigned index,
                             int top, lv_event_cb_t callback, intptr_t value) {
    if (index >= 7) return NULL;
    return chronvs_Relogio_button(parent, text, chronvs_ui_hex_offsets[index].x,
                               top + chronvs_ui_hex_offsets[index].y,
                               CHRONVS_UI_CIRCLE_SIZE, CHRONVS_UI_CIRCLE_SIZE, callback, value);
}
lv_obj_t *chronvs_Relogio_action(lv_obj_t *parent, const char *text, int x, int y,
                             int width, bool outline, lv_event_cb_t callback, intptr_t value) {
    return create_button(parent, text, x, y, width, CHRONVS_UI_ACTION_HEIGHT,
                         callback, value, outline);
}
