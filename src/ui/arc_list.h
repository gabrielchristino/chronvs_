#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "lvgl.h"

/* Finite list in the launcher style: round badges and text following the
 * screen arc, fading near the top and bottom, with the centered row snapped. */
#define CHRONVS_ARC_LIST_LIMIT 10

typedef struct {
    lv_obj_t *list;
    lv_obj_t *rows[CHRONVS_ARC_LIST_LIMIT];
    unsigned count;
    lv_timer_t *timer;
    bool dirty;
} chronvs_arc_list_t;

/* Creates the scrolling list inside parent; arc must outlive it. */
lv_obj_t *chronvs_arc_list_create(chronvs_arc_list_t *arc, lv_obj_t *parent);
/* badge: one short glyph. highlight paints the badge with the accent color. */
lv_obj_t *chronvs_arc_list_add(chronvs_arc_list_t *arc, const char *badge, const char *title,
                               const char *detail, bool highlight, lv_event_cb_t clicked,
                               intptr_t value);
/* Call after adding rows: places them and starts at the first row. */
void chronvs_arc_list_finish(chronvs_arc_list_t *arc);
