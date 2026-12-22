#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "lvgl.h"

/* Finite list in the launcher style: round badges and text following the
 * screen arc, fading near the top and bottom, with the centered row snapped.
 * Every list in the apps uses it (docs/interface.md); an action such as
 * "Nova nota" is the last row, with the badge in the accent. The limit fits
 * the twelve local and sixteen phone alarms plus the action row. */
#define CHRONVS_ARC_LIST_LIMIT 30

typedef struct {
    lv_obj_t *list;
    lv_obj_t *rows[CHRONVS_ARC_LIST_LIMIT];
    unsigned count;
    lv_timer_t *timer;
    bool dirty;
    int16_t fade_start, fade_end; /* Rows above the centre; panel pixels from it. */
} chronvs_arc_list_t;

/* Creates the scrolling list inside parent; arc must outlive it. */
lv_obj_t *chronvs_arc_list_create(chronvs_arc_list_t *arc, lv_obj_t *parent);
/* badge: one short glyph. highlight paints the badge with the accent color. */
lv_obj_t *chronvs_arc_list_add(chronvs_arc_list_t *arc, const char *badge, const char *title,
                               const char *detail, bool highlight, lv_event_cb_t clicked,
                               intptr_t value);
/* For a list under a header: rows fade out before reaching top (reference
 * pixels from the top of the screen); the bottom keeps the launcher fade. */
void chronvs_arc_list_set_top(chronvs_arc_list_t *arc, int top);
/* Replaces the second line of a row returned by chronvs_arc_list_add. */
void chronvs_arc_list_set_detail(lv_obj_t *row, const char *detail);
/* Call after adding rows: places them and starts at the first row. */
void chronvs_arc_list_finish(chronvs_arc_list_t *arc);
