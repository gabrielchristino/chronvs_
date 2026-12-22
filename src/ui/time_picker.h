#pragma once

#include <stdint.h>
#include "lvgl.h"

/* The one picker for a time or a number: the value in the middle between
 * "-" and "+" circles (hold to repeat), as in Novo alarme, Criar lembrete,
 * Ajustes > Data e hora and Ajustes > Sono. One value per step; the caller
 * moves between steps with the vertical swipe (up next, down previous), which
 * also works from the buttons; the right swipe stays the back gesture.
 * A time shows HH:MM with the part being changed in amber. Values wrap
 * around (23 -> 00). Layout (412 px reference): title 44, value 176,
 * circles of 70 px at x -/+122, hint 370. */
typedef enum { CHRONVS_PICK_HOUR, CHRONVS_PICK_MINUTE, CHRONVS_PICK_NUMBER } chronvs_pick_part_t;

typedef struct {
    lv_obj_t *value;
    chronvs_pick_part_t part;
    int min, max, current;
    uint8_t hour, minute; /* The time shown as HH:MM; current replaces one part. */
    void (*changed)(void); /* Optional, after every step of the value. */
} chronvs_time_picker_t;

/* Children of parent. For HOUR and MINUTE set hour and minute first. The
 * picker state must outlive the objects. */
void chronvs_time_picker_create(chronvs_time_picker_t *picker, lv_obj_t *parent, const char *title,
                                chronvs_pick_part_t part, int min, int max, int value);
static inline int chronvs_time_picker_value(const chronvs_time_picker_t *picker) { return picker->current; }
