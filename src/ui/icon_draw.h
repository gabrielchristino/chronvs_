#pragma once

/* Launcher icons drawn in one object (LV_EVENT_DRAW_MAIN on the 44 px icon
 * box the launcher gives create_icon). Coordinates are in that 44 x 44
 * reference box; strokes are CHRONVS_ICON_STROKE wide (2 px on the panel)
 * with round ends, in the accent, with at most one detail in the text colour
 * no thinner than the stroke (docs/interface.md). */

#include "lvgl.h"
#include "ui/control_style.h"

/* Circle behind each icon in the launcher; icons that overlap shapes (the
 * cloud over the sun) fill with it to hide what lies behind. */
#ifndef CHRONVS_ICON_BADGE
#define CHRONVS_ICON_BADGE CHRONVS_UI_SURFACE
#endif

typedef struct {
    lv_draw_ctx_t *ctx;
    lv_area_t box;
} chronvs_icon_t;

typedef void (*chronvs_icon_draw_t)(const chronvs_icon_t *icon);

/* Draws with draw on every redraw of parent. */
void chronvs_icon_bind(lv_obj_t *parent, chronvs_icon_draw_t draw);
void chronvs_icon_line(const chronvs_icon_t *icon, float x0, float y0, float x1, float y1, uint32_t color);
/* Polyline through count points (x, y pairs). */
void chronvs_icon_path(const chronvs_icon_t *icon, const float *points, unsigned count, uint32_t color);
/* Arc in LVGL degrees (0 at three o'clock, clockwise); 0..360 is a circle. */
void chronvs_icon_arc(const chronvs_icon_t *icon, float cx, float cy, float radius,
                      uint16_t start, uint16_t end, uint32_t color);
void chronvs_icon_frame(const chronvs_icon_t *icon, float x0, float y0, float x1, float y1,
                        float radius, uint32_t color);
void chronvs_icon_dot(const chronvs_icon_t *icon, float cx, float cy, float radius, uint32_t color);
/* Filled polygon through count points (x, y pairs), convex. */
void chronvs_icon_fill(const chronvs_icon_t *icon, const float *points, unsigned count, uint32_t color);
/* Filled rounded rectangle. */
void chronvs_icon_block(const chronvs_icon_t *icon, float x0, float y0, float x1, float y1,
                        float radius, uint32_t color);
/* Line wider than the stroke (gear teeth, beams). */
void chronvs_icon_bar(const chronvs_icon_t *icon, float x0, float y0, float x1, float y1,
                      lv_coord_t width, uint32_t color);
