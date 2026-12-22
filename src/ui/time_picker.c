#include "ui/time_picker.h"

#include <stdio.h>

#include "ui/Notas_font.h"
#include "ui/Relogio_widgets.h"
#include "ui/control_style.h"

static void show(chronvs_time_picker_t *picker) {
    char text[40];
    const unsigned hour = picker->part == CHRONVS_PICK_HOUR ? (unsigned)picker->current : picker->hour;
    const unsigned minute = picker->part == CHRONVS_PICK_MINUTE ? (unsigned)picker->current : picker->minute;
    if (picker->part == CHRONVS_PICK_NUMBER) snprintf(text, sizeof(text), "#F2B84B %02d#", picker->current);
    else if (picker->part == CHRONVS_PICK_HOUR) snprintf(text, sizeof(text), "#F2B84B %02u#:%02u", hour, minute);
    else snprintf(text, sizeof(text), "%02u:#F2B84B %02u#", hour, minute);
    lv_label_set_text(picker->value, text);
}

static void step(lv_event_t *event) {
    chronvs_time_picker_t *picker = lv_obj_get_user_data(lv_event_get_current_target(event));
    const int span = picker->max - picker->min + 1;
    const int delta = (int)(intptr_t)lv_event_get_user_data(event);
    picker->current = picker->min + ((picker->current - picker->min + delta) % span + span) % span;
    show(picker);
    if (picker->changed) picker->changed();
}

static lv_obj_t *circle(lv_obj_t *parent, chronvs_time_picker_t *picker, const char *text, int x, int delta) {
    lv_obj_t *button = chronvs_Relogio_action(parent, text, x, 165, 70, true, step, delta);
    lv_obj_set_height(button, CHRONVS_PX(70));
    lv_obj_set_style_radius(button, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_text_font(lv_obj_get_child(button, 0), &lv_font_montserrat_20, 0); /* Already in the firmware (list symbols). */
    lv_obj_set_user_data(button, picker);
    lv_obj_add_event_cb(button, step, LV_EVENT_LONG_PRESSED_REPEAT, (void *)(intptr_t)delta);
    return button;
}

void chronvs_time_picker_create(chronvs_time_picker_t *picker, lv_obj_t *parent, const char *title,
                                chronvs_pick_part_t part, int min, int max, int value) {
    picker->part = part;
    picker->min = min;
    picker->max = max;
    picker->current = value < min ? min : value > max ? max : value;
    lv_obj_t *heading = chronvs_Relogio_label(parent, title, 44, &chronvs_Notas_font); /* Below the top clock. */
    lv_obj_set_style_text_color(heading, lv_color_hex(CHRONVS_UI_ACCENT), 0);
    picker->value = chronvs_Relogio_label(parent, "", 176, CHRONVS_FONT_48);
    lv_label_set_recolor(picker->value, true);
    circle(parent, picker, "-", -122, -1);
    circle(parent, picker, "+", 122, 1);
    chronvs_Relogio_label(parent, "Deslize para cima", 370, CHRONVS_FONT_12);
    show(picker);
}
