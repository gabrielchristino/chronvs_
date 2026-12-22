#include "ui/icon_draw.h"

#include <math.h>

#include "ui/layout.h"

#define CHRONVS_ICON_STROKE CHRONVS_PX(3) /* 2 px on the panel. */

static lv_coord_t map(const chronvs_icon_t *icon, float value, bool vertical) {
    const lv_coord_t size = vertical ? lv_area_get_height(&icon->box) : lv_area_get_width(&icon->box);
    return (vertical ? icon->box.y1 : icon->box.x1) + (lv_coord_t)lroundf(value * size / 44.0f);
}

static float scale(const chronvs_icon_t *icon, float value) {
    return value * lv_area_get_width(&icon->box) / 44.0f;
}

static void draw_event(lv_event_t *event) {
    chronvs_icon_t icon = {.ctx = lv_event_get_draw_ctx(event)};
    lv_obj_get_coords(lv_event_get_target(event), &icon.box);
    ((chronvs_icon_draw_t)lv_event_get_user_data(event))(&icon);
}

void chronvs_icon_bind(lv_obj_t *parent, chronvs_icon_draw_t draw) {
    lv_obj_add_event_cb(parent, draw_event, LV_EVENT_DRAW_MAIN, (void *)draw);
    lv_obj_invalidate(parent);
}

void chronvs_icon_bar(const chronvs_icon_t *icon, float x0, float y0, float x1, float y1,
                      lv_coord_t width, uint32_t color) {
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.width = width;
    line.color = lv_color_hex(color);
    line.round_start = line.round_end = 1;
    const lv_point_t a = {map(icon, x0, false), map(icon, y0, true)};
    const lv_point_t b = {map(icon, x1, false), map(icon, y1, true)};
    lv_draw_line(icon->ctx, &line, &a, &b);
}

void chronvs_icon_line(const chronvs_icon_t *icon, float x0, float y0, float x1, float y1, uint32_t color) {
    chronvs_icon_bar(icon, x0, y0, x1, y1, CHRONVS_ICON_STROKE, color);
}

void chronvs_icon_path(const chronvs_icon_t *icon, const float *points, unsigned count, uint32_t color) {
    for (unsigned i = 1; i < count; ++i)
        chronvs_icon_line(icon, points[2 * i - 2], points[2 * i - 1], points[2 * i], points[2 * i + 1], color);
}

void chronvs_icon_arc(const chronvs_icon_t *icon, float cx, float cy, float radius,
                      uint16_t start, uint16_t end, uint32_t color) {
    lv_draw_arc_dsc_t arc;
    lv_draw_arc_dsc_init(&arc);
    arc.width = CHRONVS_ICON_STROKE;
    arc.color = lv_color_hex(color);
    arc.rounded = 1;
    const lv_point_t center = {map(icon, cx, false), map(icon, cy, true)};
    lv_draw_arc(icon->ctx, &arc, &center, (uint16_t)lroundf(scale(icon, radius)), start, end);
}

void chronvs_icon_frame(const chronvs_icon_t *icon, float x0, float y0, float x1, float y1,
                        float radius, uint32_t color) {
    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.bg_opa = LV_OPA_TRANSP;
    rect.border_width = CHRONVS_ICON_STROKE;
    rect.border_color = lv_color_hex(color);
    rect.radius = (lv_coord_t)lroundf(scale(icon, radius));
    const lv_area_t area = {map(icon, x0, false), map(icon, y0, true), map(icon, x1, false), map(icon, y1, true)};
    lv_draw_rect(icon->ctx, &rect, &area);
}

void chronvs_icon_dot(const chronvs_icon_t *icon, float cx, float cy, float radius, uint32_t color) {
    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.bg_color = lv_color_hex(color);
    rect.radius = LV_RADIUS_CIRCLE;
    const lv_coord_t r = (lv_coord_t)lroundf(scale(icon, radius));
    const lv_coord_t x = map(icon, cx, false), y = map(icon, cy, true);
    const lv_area_t area = {x - r, y - r, x + r, y + r};
    lv_draw_rect(icon->ctx, &rect, &area);
}

void chronvs_icon_fill(const chronvs_icon_t *icon, const float *points, unsigned count, uint32_t color) {
    lv_point_t mapped[8];
    if (count > 8) count = 8;
    for (unsigned i = 0; i < count; ++i)
        mapped[i] = (lv_point_t){map(icon, points[2 * i], false), map(icon, points[2 * i + 1], true)};
    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.bg_color = lv_color_hex(color);
    lv_draw_polygon(icon->ctx, &rect, mapped, (uint16_t)count);
}

void chronvs_icon_block(const chronvs_icon_t *icon, float x0, float y0, float x1, float y1,
                        float radius, uint32_t color) {
    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.bg_color = lv_color_hex(color);
    rect.radius = (lv_coord_t)lroundf(scale(icon, radius));
    const lv_area_t area = {map(icon, x0, false), map(icon, y0, true), map(icon, x1, false), map(icon, y1, true)};
    lv_draw_rect(icon->ctx, &rect, &area);
}
