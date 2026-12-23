/* Watch face ("watch", internal app): analog dial with the date ring and
 * the hour, weekday and temperature subdials. Drawn in one LV_EVENT_DRAW_MAIN
 * callback; the ring comes from a prerendered image and only the visible
 * clip is redrawn. Static at rest: refreshed on wake, on return and once a
 * second while a 600 ms hold lasts (see docs/interface.md). */
#include <string.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "lvgl.h"

#include "apps/watch_app.h"
#include "apps/app_catalog.h"
#include "services/Relogio_service.h"
#include "services/weather_service.h"
#include "services/phone_notifications.h"
#include "services/watch_face.h"
#include "services/weather_data.h"
#include "ui/face_font.h"
#include "ui/weather_icon.h"
#include "core/app_manager.h"
#include "ui/system_ui.h"
#include "ui/layout.h"
#include "src/draw/sw/lv_draw_sw.h"
#if LV_COLOR_DEPTH != 16 || LV_COLOR_16_SWAP != 1
#error "Regenerate the watch ring cache before changing its RGB565 format"
#endif
#include "c3/watch_background.h"
#include "c3/phone_photo.h"
#include "c3/phone_features.h"
#include "services/phone_calendar.h"
#include "ui/Notas_font.h"
#include <time.h>
static lv_color_t *ring_cache_line;
static void set_time(const chronvs_time_t *time);

#define DISPLAY_SIZE CHRONVS_SCREEN_SIZE
#define WATCH_SCALE ((float)DISPLAY_SIZE / CHRONVS_LAYOUT_REFERENCE)
#define PI_F 3.14159265358979323846f

/* Ressence-inspired palette, tuned for the SPD2010 IPS panel. */
#define COLOR_VOID       0x050706
#define COLOR_BEZEL      0x69716B
#define COLOR_BEZEL_DARK 0x1B211E
#define COLOR_DATE_RING  0x637461
#define COLOR_FACE       0x9EAD97
#define COLOR_FACE_DARK  0x91A18B
#define COLOR_INK        0xF2F2E9
#define COLOR_INK_DIM    0xD2D8CE
#define COLOR_TRACK      0x748173
#define COLOR_ORANGE     0xF2B84B
#define COLOR_RED        0xE47470
#define COLOR_BLUE       0x62A9D5

#define DATE_FONT CHRONVS_FONT_14
#define DIAL_FONT CHRONVS_FONT_20

typedef struct {
    float x;
    float y;
} point_f_t;

static lv_obj_t *clock_face;

/* A useful fallback also makes the visual testable before the RTC is set. */
static chronvs_time_t displayed_time = {
    .second = 0, .minute = 0, .hour = 12, .day = 18,
    .weekday = 3, .month = 11, .year = 26, .valid = true,
};
static lv_timer_t *animation_timer;
static float ambient_temperature_c = NAN;
static bool time_known;
/* Data of the phone-chosen faces, read on every refresh like the temperature. */
static chronvs_weather_snapshot_t face_weather;
static unsigned face_unread;
static int64_t face_next_event = -1; /* Seconds to the next alarm or reminder. */
/* Complications from the phone. */
static int8_t face_phone_battery = -1;
static int32_t face_phone_alarm = -1; /* Minute of the day of the next Android alarm in 24 h. */
static bool face_event_valid;
static chronvs_phone_event_t face_event; /* Next phone calendar event in 24 h. */

/* Geometry only, never pixels. Reused across partial-buffer draw calls. */
static struct {
    bool valid;
    uint8_t day;
    float cx, cy;
    lv_point_t dates[31];
    lv_point_t minutes[12];
} chapter;

static const char date_text[31][3] = {
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11",
    "12", "13", "14", "15", "16", "17", "18", "19", "20", "21",
    "22", "23", "24", "25", "26", "27", "28", "29", "30", "31",
};
static const char minute_text[12][3] = {
    "0", "5", "10", "15", "20", "25", "30", "35", "40", "45", "50", "55",
};

typedef struct {
    lv_area_t bounds;
    lv_area_t parent_bounds;
} circle_cover_t;
static circle_cover_t circle_covers[2];
static unsigned circle_cover_count;

/* Only omit pixels strictly inside an opaque circle. Keep two pixels of
 * safety for integer rounding and antialiasing along the panel edge. */
static bool covered_by_circle(const lv_area_t *area, const lv_area_t *clip) {
    if (!circle_cover_count) return false;
    lv_area_t part;
    if (!_lv_area_intersect(&part, area, clip)) return false;
    for (unsigned i = 0; i < circle_cover_count; ++i) {
        const circle_cover_t *cover = &circle_covers[i];
        if (part.x1 < cover->parent_bounds.x1 || part.x2 > cover->parent_bounds.x2 ||
            part.y1 < cover->parent_bounds.y1 || part.y2 > cover->parent_bounds.y2) continue;
        /* Doubled coordinates avoid floating point and half-pixel centers. */
        const int cx = cover->bounds.x1 + cover->bounds.x2;
        const int cy = cover->bounds.y1 + cover->bounds.y2;
        const int radius = cover->bounds.x2 - cover->bounds.x1 - 4;
        const int dx = LV_MAX(LV_ABS(2 * part.x1 - cx), LV_ABS(2 * part.x2 - cx));
        const int dy = LV_MAX(LV_ABS(2 * part.y1 - cy), LV_ABS(2 * part.y2 - cy));
        if (radius > 0 && dx * dx + dy * dy < radius * radius) return true;
    }
    return false;
}

/* Trim opaque, rectangular siblings entering from an edge. LVGL's normal
 * cover test only skips this custom drawing when a whole buffer is covered.
 * Walking up also finds the quick panel above the app content layer. */
static bool visible_clock_clip(lv_obj_t *object, lv_area_t *clip) {
    circle_cover_count = 0;
    for (lv_obj_t *node = object; lv_obj_get_parent(node) != NULL;
         node = lv_obj_get_parent(node)) {
        lv_obj_t *parent = lv_obj_get_parent(node);
        const uint32_t count = lv_obj_get_child_cnt(parent);
        for (uint32_t i = lv_obj_get_index(node) + 1; i < count; ++i) {
            lv_obj_t *cover = lv_obj_get_child(parent, i);
            if (lv_obj_has_flag(cover, LV_OBJ_FLAG_HIDDEN) ||
                lv_obj_get_style_opa(cover, 0) != LV_OPA_COVER ||
                lv_obj_get_style_bg_opa(cover, 0) != LV_OPA_COVER ||
                lv_obj_get_style_opa_layered(cover, 0) != LV_OPA_COVER ||
                lv_obj_get_style_transform_angle(cover, 0) != 0 ||
                lv_obj_get_style_transform_zoom(cover, 0) != 256) continue;
            const lv_coord_t radius = lv_obj_get_style_radius(cover, 0);
            if (radius != 0) {
                if (radius == LV_RADIUS_CIRCLE &&
                    lv_area_get_width(&cover->coords) == lv_area_get_height(&cover->coords) &&
                    lv_obj_get_style_radius(parent, 0) == 0 &&
                    lv_obj_get_style_opa(parent, 0) == LV_OPA_COVER &&
                    lv_obj_get_style_opa_layered(parent, 0) == LV_OPA_COVER &&
                    circle_cover_count < 2) {
                    circle_covers[circle_cover_count++] = (circle_cover_t){
                        .bounds = cover->coords, .parent_bounds = parent->coords};
                }
                continue;
            }
            lv_area_t area;
            if (!_lv_area_intersect(&area, &cover->coords, &parent->coords) ||
                !_lv_area_intersect(&area, &area, clip)) continue;
            if (area.x1 == clip->x1 && area.x2 == clip->x2) {
                if (area.y1 == clip->y1) clip->y1 = area.y2 + 1;
                else if (area.y2 == clip->y2) clip->y2 = area.y1 - 1;
            } else if (area.y1 == clip->y1 && area.y2 == clip->y2) {
                if (area.x1 == clip->x1) clip->x1 = area.x2 + 1;
                else if (area.x2 == clip->x2) clip->x2 = area.x1 - 1;
            }
            if (clip->x1 > clip->x2 || clip->y1 > clip->y2) return false;
        }
    }
    return true;
}

static bool dial_visible(lv_draw_ctx_t *ctx, float cx, float cy, float radius) {
    /* Include rounding and antialiasing beyond the nominal dial bounds. */
    radius = radius * WATCH_SCALE + 2;
    return cx + radius >= ctx->clip_area->x1 &&
           cx - radius <= ctx->clip_area->x2 &&
           cy + radius >= ctx->clip_area->y1 &&
           cy - radius <= ctx->clip_area->y2;
}

static float clampf(float value, float min_value, float max_value) {
    if (value < min_value) return min_value;
    if (value > max_value) return max_value;
    return value;
}

static float radians(float degrees) {
    return degrees * PI_F / 180.0f;
}

/* Angles in this file use watch convention: 0 at 12, clockwise positive. */
static lv_point_t polar_point(float cx, float cy, float radius, float angle_deg) {
    const float angle = radians(angle_deg);
    radius *= WATCH_SCALE;
    lv_point_t p = {
        .x = (lv_coord_t)lroundf(cx + sinf(angle) * radius),
        .y = (lv_coord_t)lroundf(cy - cosf(angle) * radius),
    };
    return p;
}

static void update_chapter_geometry(float cx, float cy, uint8_t day) {
    const bool moved = !chapter.valid || chapter.cx != cx || chapter.cy != cy;
    if (moved) {
        for (int marker = 0; marker < 12; ++marker) {
            chapter.minutes[marker] = polar_point(cx, cy, 168, marker * 30.0f);
        }
    }
    if (moved || chapter.day != day) {
        const float date_step = 360.0f / 31.0f;
        const float date_rotation = 180.0f - (day - 1) * date_step;
        for (int date = 1; date <= 31; ++date) {
            const float angle = (date - 1) * date_step + date_rotation;
            chapter.dates[date - 1] = polar_point(cx, cy, 195, angle);
        }
    }
    chapter.cx = cx;
    chapter.cy = cy;
    chapter.day = day;
    chapter.valid = true;
}

static void draw_circle(lv_draw_ctx_t *ctx, float cx, float cy, float radius,
                        uint32_t fill, uint32_t border, int border_width) {
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_color = lv_color_hex(fill);
    dsc.bg_opa = LV_OPA_COVER;
    dsc.radius = LV_RADIUS_CIRCLE;
    dsc.border_color = lv_color_hex(border);
    dsc.border_opa = border_width > 0 ? LV_OPA_COVER : LV_OPA_TRANSP;
    dsc.border_width = CHRONVS_PX(border_width);
    radius *= WATCH_SCALE;

    lv_area_t area = {
        .x1 = (lv_coord_t)lroundf(cx - radius),
        .y1 = (lv_coord_t)lroundf(cy - radius),
        .x2 = (lv_coord_t)lroundf(cx + radius),
        .y2 = (lv_coord_t)lroundf(cy + radius),
    };
    if (covered_by_circle(&area, ctx->clip_area)) return;
    lv_draw_rect(ctx, &dsc, &area);
}

static void draw_line(lv_draw_ctx_t *ctx, lv_point_t start, lv_point_t end,
                      uint32_t color, int width, bool rounded) {
    /* Conservative bounds include stroke width, round caps and antialiasing. */
    width = CHRONVS_PX(width);
    const int margin = width + 2;
    const lv_area_t *clip = ctx->clip_area;
    if ((start.x < clip->x1 - margin && end.x < clip->x1 - margin) ||
        (start.x > clip->x2 + margin && end.x > clip->x2 + margin) ||
        (start.y < clip->y1 - margin && end.y < clip->y1 - margin) ||
        (start.y > clip->y2 + margin && end.y > clip->y2 + margin)) return;
    const lv_area_t bounds = {LV_MIN(start.x,end.x)-margin, LV_MIN(start.y,end.y)-margin,
                             LV_MAX(start.x,end.x)+margin, LV_MAX(start.y,end.y)+margin};
    if (covered_by_circle(&bounds, clip)) return;
    lv_draw_line_dsc_t dsc;
    lv_draw_line_dsc_init(&dsc);
    dsc.color = lv_color_hex(color);
    dsc.width = width;
    dsc.opa = LV_OPA_COVER;
    dsc.round_start = rounded;
    dsc.round_end = rounded;
    lv_draw_line(ctx, &dsc, &start, &end);
}

static void draw_radial_line(lv_draw_ctx_t *ctx, float cx, float cy,
                             float inner_radius, float outer_radius,
                             float angle, uint32_t color, int width) {
    draw_line(ctx, polar_point(cx, cy, inner_radius, angle),
              polar_point(cx, cy, outer_radius, angle), color, width, true);
}

static void draw_text(lv_draw_ctx_t *ctx, float cx, float cy, const char *text,
                      const lv_font_t *font, uint32_t color, int width) {
    width = CHRONVS_PX(width);
    const lv_coord_t height = lv_font_get_line_height(font);
    lv_area_t area = {
        .x1 = (lv_coord_t)lroundf(cx - width / 2.0f),
        .y1 = (lv_coord_t)lroundf(cy - height / 2.0f),
        .x2 = (lv_coord_t)lroundf(cx + width / 2.0f),
        .y2 = (lv_coord_t)lroundf(cy + height / 2.0f),
    };
    /* Same label bounds checked by LVGL, before descriptor initialization. */
    lv_area_t intersection;
    if (!_lv_area_intersect(&intersection, &area, ctx->clip_area)) return;
    if (covered_by_circle(&area, ctx->clip_area)) return;
    lv_draw_label_dsc_t dsc;
    lv_draw_label_dsc_init(&dsc);
    dsc.font = font;
    dsc.color = lv_color_hex(color);
    dsc.align = LV_TEXT_ALIGN_CENTER;
    lv_draw_label(ctx, &dsc, &area, text, NULL);
}

static int normalize_lv_arc_angle(float watch_angle) {
    int result = (int)lroundf(watch_angle - 90.0f) % 360;
    return result < 0 ? result + 360 : result;
}

static void draw_arc(lv_draw_ctx_t *ctx, float cx, float cy, int radius,
                     float start_watch_angle, float end_watch_angle,
                     uint32_t color, int width) {
    radius = CHRONVS_PX(radius);
    width = CHRONVS_PX(width);
    if (circle_cover_count) {
        const lv_area_t bounds = {(lv_coord_t)floorf(cx-radius-width-2),
            (lv_coord_t)floorf(cy-radius-width-2), (lv_coord_t)ceilf(cx+radius+width+2),
            (lv_coord_t)ceilf(cy+radius+width+2)};
        if (covered_by_circle(&bounds, ctx->clip_area)) return;
    }
    lv_draw_arc_dsc_t dsc;
    lv_draw_arc_dsc_init(&dsc);
    dsc.color = lv_color_hex(color);
    dsc.width = width;
    dsc.rounded = true;
    lv_point_t center = {.x = (lv_coord_t)cx, .y = (lv_coord_t)cy};
    lv_draw_arc(ctx, &dsc, &center, radius,
                normalize_lv_arc_angle(start_watch_angle),
                normalize_lv_arc_angle(end_watch_angle));
}

static void draw_hand(lv_draw_ctx_t *ctx, float cx, float cy, float tail,
                      float length, float angle, uint32_t color, int width) {
    draw_line(ctx, polar_point(cx, cy, -tail, angle),
              polar_point(cx, cy, length, angle), color, width, true);
}

static bool draw_cached_case(lv_draw_ctx_t *ctx, float cx, float cy) {
    const float center = (DISPLAY_SIZE - 1) * 0.5f;
    /* The exact pixels apply to the stationary face with no external mask. */
    if (!ring_cache_line || cx != center || cy != center ||
        ctx->draw_rect != lv_draw_sw_rect || lv_draw_mask_is_any(ctx->clip_area)) return false;

    const int first_y = LV_MAX(0, ctx->clip_area->y1);
    const int last_y = LV_MIN(DISPLAY_SIZE - 1, ctx->clip_area->y2);
    for (int y = first_y; y <= last_y; ++y) {
        lv_area_t row = {0, y, DISPLAY_SIZE - 1, y};
        if (covered_by_circle(&row, ctx->clip_area)) continue;
        unsigned x = 0;
        for (unsigned run = watch_ring_offsets[y]; run < watch_ring_offsets[y + 1]; ++run) {
            lv_color_t color = {.full = watch_ring_runs[run][1]};
            const unsigned end = watch_ring_runs[run][0];
            while (x < end) ring_cache_line[x++] = color;
        }
        lv_draw_sw_blend_dsc_t blend = {
            .blend_area = &row, .src_buf = ring_cache_line, .opa = LV_OPA_COVER,
        };
        lv_draw_sw_blend(ctx, &blend);
    }
    return true;
}

static void draw_case_rings(lv_draw_ctx_t *ctx, float cx, float cy) {

    /* Overscan hides the antialiased edge beyond the round panel aperture. */
    draw_circle(ctx, cx, cy, 206, COLOR_DATE_RING, COLOR_TRACK, 1);
    draw_circle(ctx, cx, cy, 183, COLOR_FACE_DARK, COLOR_TRACK, 2);
}

static void draw_case_dates(lv_draw_ctx_t *ctx) {
    /* Independent date ring: today's number always meets the marker at 6. */
    for (int date = 1; date <= 31; ++date) {
        lv_point_t p = chapter.dates[date - 1];
        draw_text(ctx, p.x, p.y, date_text[date - 1], DATE_FONT, COLOR_INK_DIM, 24);
    }

}

/* Drawn after the mother disk so its type can never be erased by that disk. */
static void draw_minute_chapter(lv_draw_ctx_t *ctx) {

    for (int marker = 0; marker < 12; ++marker) {
        /* The 30-minute position is reserved for the fixed marker. */
        if (marker == 6) continue;
        lv_point_t p = chapter.minutes[marker];
        draw_text(ctx, p.x, p.y, minute_text[marker], DIAL_FONT,
                  COLOR_INK, 34);
    }
}

static void draw_mother_face(lv_draw_ctx_t *ctx, float cx, float cy) {
    draw_circle(ctx, cx, cy, 154, COLOR_FACE, COLOR_TRACK, 1);
}

static void draw_mother_disk(lv_draw_ctx_t *ctx, float cx, float cy,
                             float minute_angle, bool draw_face) {
    if (draw_face) draw_mother_face(ctx, cx, cy);

    /* The dominant minute hand runs from the center to the disk edge. */
    draw_hand(ctx, cx, cy, 0, 149, minute_angle, COLOR_INK, 8);
    draw_circle(ctx, cx, cy, 4, COLOR_FACE_DARK, COLOR_INK_DIM, 1);
}

static void draw_hour_dial(lv_draw_ctx_t *ctx, float cx, float cy,
                           float hour_angle) {
    if (!dial_visible(ctx, cx, cy, 73)) return;
    static const char *numbers[] = {"", "1", "", "3", "", "5",
                                    "", "7", "", "9", "", "11"};
    draw_circle(ctx, cx, cy, 75, COLOR_FACE, COLOR_TRACK, 2);

    for (int hour = 0; hour < 12; ++hour) {
        if (numbers[hour][0] != '\0') {
            lv_point_t p = polar_point(cx, cy, 63, hour * 30.0f);
            draw_text(ctx, p.x, p.y, numbers[hour], DIAL_FONT,
                      COLOR_INK, 28);
        }
        else if (hour != 0) {
            /* Even hours use bars; odd hours use numerals, like the original. */
            draw_radial_line(ctx, cx, cy, 60, 70, hour * 30.0f,
                             COLOR_INK_DIM, 4);
        }
        else {
            lv_point_t p = polar_point(cx, cy, 63, hour * 30.0f);
            draw_text(ctx, p.x, p.y, "P", DIAL_FONT,
                      COLOR_INK_DIM, 28);
        }
    }


    draw_hand(ctx, cx, cy, 0, 46, hour_angle, COLOR_INK, 8);
}

static void draw_weekday_dial(lv_draw_ctx_t *ctx, float cx, float cy,
                              float weekday_angle, uint8_t weekday,
                              uint8_t hour) {
    if (!dial_visible(ctx, cx, cy, 48)) return;
    draw_circle(ctx, cx, cy, 48, COLOR_FACE, COLOR_TRACK, 2);

    for (int day = 0; day < 7; ++day) {
        const float center_angle = day * (360.0f / 7.0f);
        const uint32_t color = (day == weekday) ? COLOR_RED : COLOR_INK_DIM;
        draw_arc(ctx, cx, cy, 42, center_angle - 16.0f,
                 center_angle + 16.0f, color, 4);
    }

    draw_hand(ctx, cx, cy, 0, 28, weekday_angle, COLOR_INK, 4);
}

static void draw_temperature_dial(lv_draw_ctx_t *ctx, float cx, float cy,
                                  float temperature_c) {
    if (!dial_visible(ctx, cx, cy, 48)) return;
    draw_circle(ctx, cx, cy, 48, COLOR_FACE, COLOR_TRACK, 2);

    for (int day = 0; day < 5; ++day) {
        const float center_angle = day * (360.0f / 5.0f);
        uint32_t color = day == 2 ? COLOR_BLUE : day == 3 ? COLOR_ORANGE : COLOR_INK_DIM;
        draw_arc(ctx, cx, cy, 42, center_angle - 30.0f,
                 center_angle + 30.0f, color, 4);
    }

    // draw_arc(ctx, cx, cy, 42, 200, 275, COLOR_BLUE, 4);
    // draw_arc(ctx, cx, cy, 42, 85, 160, COLOR_ORANGE, 4);

    if (isnan(temperature_c)) {
        draw_text(ctx, cx, cy, "--", CHRONVS_FONT_18, COLOR_INK, 36);
        return;
    }
    const float normalized = (clampf(temperature_c, -20.0f, 60.0f) + 20.0f) / 80.0f;
    const float needle_angle = -120.0f + normalized * 240.0f;
    draw_hand(ctx, cx, cy, 0, 28, needle_angle, COLOR_INK, 4);
}

static void draw_date_marker(lv_draw_ctx_t *ctx, float cx, float cy) {
    lv_point_t triangle[3] = {
        {.x = (lv_coord_t)cx,       .y = (lv_coord_t)(cy + 178 * WATCH_SCALE)},
        {.x = (lv_coord_t)(cx - 9 * WATCH_SCALE), .y = (lv_coord_t)(cy + 162 * WATCH_SCALE)},
        {.x = (lv_coord_t)(cx + 9 * WATCH_SCALE), .y = (lv_coord_t)(cy + 162 * WATCH_SCALE)},
    };
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_color = lv_color_hex(COLOR_ORANGE);
    dsc.bg_opa = LV_OPA_COVER;
    dsc.border_width = 1;
    dsc.border_color = lv_color_hex(COLOR_INK_DIM);
    lv_draw_polygon(ctx, &dsc, triangle, 3);

    draw_circle(ctx, cx - 1, cy + 168 * WATCH_SCALE, 3, COLOR_BEZEL_DARK, COLOR_BEZEL_DARK, 0);
}

/* Faces chosen on the phone (services/watch_face_spec.h). */
static const char *const weekday_names[7] = {"DOM", "SEG", "TER", "QUA", "QUI", "SEX", "SAB"};
static const char *const month_names[12] = {"JAN", "FEV", "MAR", "ABR", "MAI", "JUN",
                                            "JUL", "AGO", "SET", "OUT", "NOV", "DEZ"};

static const lv_font_t *face_font(const chronvs_face_element_t *element) {
    switch (element->size) {
        case 1: return &lv_font_montserrat_14;
        case 2: return &lv_font_montserrat_20;
        case 4: /* The big fonts have digits only. */
            return chronvs_face_kind_is_numeric(element->kind) ? &face_digits_60 : &lv_font_montserrat_28;
        case 5:
            return chronvs_face_kind_is_numeric(element->kind) ? &face_digits_80 : &lv_font_montserrat_28;
        default: return &lv_font_montserrat_28;
    }
}

/* Text of a text element; false when it shows nothing now. */
static bool face_text(const chronvs_face_element_t *element, char *text, size_t capacity) {
    const chronvs_time_t *t = &displayed_time;
    const unsigned weekday = t->weekday % 7, month = (t->month + 11) % 12; /* month 1-12 */
    switch (element->kind) {
        case CHRONVS_FACE_TIME: snprintf(text, capacity, "%02u:%02u", t->hour, t->minute); break;
        case CHRONVS_FACE_HOUR: snprintf(text, capacity, "%02u", t->hour); break;
        case CHRONVS_FACE_MINUTE: snprintf(text, capacity, "%02u", t->minute); break;
        case CHRONVS_FACE_SECOND: snprintf(text, capacity, "%02u", t->second); break;
        case CHRONVS_FACE_DATE: snprintf(text, capacity, "%u %s", t->day, month_names[month]); break;
        case CHRONVS_FACE_WEEKDAY: snprintf(text, capacity, "%s", weekday_names[weekday]); break;
        case CHRONVS_FACE_DAY: snprintf(text, capacity, "%u", t->day); break;
        case CHRONVS_FACE_MONTH: snprintf(text, capacity, "%s", month_names[month]); break;
        case CHRONVS_FACE_YEAR: snprintf(text, capacity, "%u", 2000u + t->year); break;
        case CHRONVS_FACE_TEMP:
            if (face_weather.valid) snprintf(text, capacity, "%.0f°", face_weather.temperature_c);
            else snprintf(text, capacity, "--");
            break;
        case CHRONVS_FACE_RANGE:
            if (!face_weather.valid) return false;
            snprintf(text, capacity, "%.0f° / %.0f°", face_weather.minimum_c, face_weather.maximum_c);
            break;
        case CHRONVS_FACE_ALARM: {
            if (face_next_event < 0 || face_next_event >= 24 * 3600) return false;
            const unsigned minutes = (t->hour * 60u + t->minute + (unsigned)((face_next_event + t->second) / 60)) % 1440;
            snprintf(text, capacity, "%02u:%02u", minutes / 60, minutes % 60);
            break;
        }
        case CHRONVS_FACE_UNREAD:
            if (!face_unread) return false;
            snprintf(text, capacity, "%u", face_unread);
            break;
        case CHRONVS_FACE_LABEL: snprintf(text, capacity, "%s", element->text); break;
        case CHRONVS_FACE_PHONE_BATTERY:
            if (face_phone_battery < 0) return false;
            snprintf(text, capacity, "%d%%", face_phone_battery);
            break;
        case CHRONVS_FACE_PHONE_ALARM:
            if (face_phone_alarm < 0) return false;
            snprintf(text, capacity, "%02ld:%02ld", (long)(face_phone_alarm / 60), (long)(face_phone_alarm % 60));
            break;
        case CHRONVS_FACE_EVENT: {
            chronvs_time_t start;
            if (!face_event_valid || face_event.all_day ||
                !chronvs_phone_calendar_local(face_event.start, false, &start)) return false;
            snprintf(text, capacity, "%02u:%02u", start.hour, start.minute);
            break;
        }
        case CHRONVS_FACE_EVENT_TITLE: {
            if (!face_event_valid || !face_event.title[0]) return false;
            /* At most EVENT_TITLE_CHARS characters (UTF-8), then "...". */
            enum { EVENT_TITLE_CHARS = 16 };
            size_t used = 0;
            unsigned chars = 0;
            const char *p = face_event.title;
            while (*p && chars < EVENT_TITLE_CHARS) {
                size_t length = 1;
                while ((p[length] & 0xC0) == 0x80) ++length;
                if (used + length + 4 > capacity) break;
                memcpy(text + used, p, length);
                used += length;
                p += length;
                ++chars;
            }
            if (*p && used + 4 <= capacity) { memcpy(text + used, "...", 3); used += 3; }
            text[used] = '\0';
            break;
        }
        default: return false;
    }
    return true;
}

static void draw_ring(lv_draw_ctx_t *ctx, float cx, float cy, float radius, uint32_t color, int width) {
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_opa = LV_OPA_TRANSP;
    dsc.radius = LV_RADIUS_CIRCLE;
    dsc.border_color = lv_color_hex(color);
    dsc.border_opa = LV_OPA_COVER;
    dsc.border_width = LV_MAX(1, CHRONVS_PX(width));
    radius *= WATCH_SCALE;
    const lv_area_t area = {(lv_coord_t)lroundf(cx - radius), (lv_coord_t)lroundf(cy - radius),
                            (lv_coord_t)lroundf(cx + radius), (lv_coord_t)lroundf(cy + radius)};
    lv_area_t visible;
    if (!_lv_area_intersect(&visible, &area, ctx->clip_area)) return;
    lv_draw_rect(ctx, &dsc, &area);
}

/* Numbers with tabular digits: every digit takes the cell of the widest one,
 * so "10" is as wide as "11" and a number never grows into its neighbour.
 * Each glyph is drawn centred in its cell; ":", "-" and "°" keep their width. */
static void draw_tabular(lv_draw_ctx_t *ctx, float cx, float cy, const char *text, const lv_font_t *font,
                         uint32_t color) {
    uint16_t cell = 0;
    for (uint32_t digit = '0'; digit <= '9'; ++digit) {
        const uint16_t w = lv_font_get_glyph_width(font, digit, 0);
        if (w > cell) cell = w;
    }
    uint32_t letters[24];
    uint16_t widths[24];
    uint8_t starts[25];
    unsigned count = 0;
    float total = 0;
    for (uint32_t i = 0; text[i] && count < 24;) {
        starts[count] = (uint8_t)i;
        const uint32_t letter = _lv_txt_encoded_next(text, &i);
        starts[count + 1] = (uint8_t)i;
        letters[count] = letter;
        widths[count] = letter >= '0' && letter <= '9' ? cell : lv_font_get_glyph_width(font, letter, 0);
        total += widths[count++];
    }
    const lv_coord_t height = lv_font_get_line_height(font);
    lv_area_t whole = {(lv_coord_t)lroundf(cx - total / 2), (lv_coord_t)lroundf(cy - height / 2.0f),
                       (lv_coord_t)lroundf(cx + total / 2), (lv_coord_t)lroundf(cy + height / 2.0f)};
    lv_area_t clip;
    if (!_lv_area_intersect(&clip, &whole, ctx->clip_area) || covered_by_circle(&whole, ctx->clip_area)) return;
    lv_draw_label_dsc_t dsc;
    lv_draw_label_dsc_init(&dsc);
    dsc.font = font;
    dsc.color = lv_color_hex(color);
    float left = cx - total / 2;
    for (unsigned n = 0; n < count; ++n) {
        const uint16_t own = lv_font_get_glyph_width(font, letters[n], 0);
        char glyph[5] = {0};
        memcpy(glyph, text + starts[n], (size_t)(starts[n + 1] - starts[n]) < 4 ? starts[n + 1] - starts[n] : 4);
        lv_area_t area = {(lv_coord_t)lroundf(left + (widths[n] - own) / 2.0f), whole.y1, 0, whole.y2};
        area.x2 = area.x1 + own + 2;
        lv_draw_label(ctx, &dsc, &area, glyph, NULL);
        left += widths[n];
    }
}

static void draw_face_element(lv_draw_ctx_t *ctx, const lv_area_t *coords, const chronvs_face_element_t *e,
                              float hour_angle, float minute_angle) {
    const float x = coords->x1 + e->x * WATCH_SCALE, y = coords->y1 + e->y * WATCH_SCALE;
    if (chronvs_face_kind_is_text(e->kind)) {
        char text[80];
        if (!face_text(e, text, sizeof(text))) return;
        /* Event titles may hold accents, which only the Notas font has. */
        const lv_font_t *font = e->kind == CHRONVS_FACE_EVENT_TITLE ? &chronvs_Notas_font : face_font(e);
        if (chronvs_face_kind_is_numeric(e->kind)) {
            draw_tabular(ctx, x, y, text, font, e->color);
            return;
        }
        lv_point_t size;
        lv_txt_get_size(&size, text, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        /* draw_text takes the width in reference px. */
        draw_text(ctx, x, y, text, font, e->color, (int)lroundf((size.x + 4) / WATCH_SCALE) + 1);
        return;
    }
    switch (e->kind) {
        case CHRONVS_FACE_PHOTO: {
            /* The photo covers the screen; its colour stands in until it arrives. */
            const void *pixels = chronvs_phone_photo_background((uint32_t)e->extra);
            if (!pixels) {
                lv_draw_rect_dsc_t fill;
                lv_draw_rect_dsc_init(&fill);
                fill.bg_color = lv_color_hex(e->color);
                fill.bg_opa = LV_OPA_COVER;
                lv_draw_rect(ctx, &fill, coords);
                break;
            }
            static lv_img_dsc_t image = {
                .header = {.cf = LV_IMG_CF_TRUE_COLOR, .w = CHRONVS_PHONE_PHOTO_MAX_SIDE,
                           .h = CHRONVS_PHONE_PHOTO_MAX_SIDE},
                .data_size = CHRONVS_PHONE_PHOTO_MAX_SIDE * CHRONVS_PHONE_PHOTO_MAX_SIDE * 2,
            };
            image.data = pixels;
            lv_draw_img_dsc_t dsc;
            lv_draw_img_dsc_init(&dsc);
            const lv_area_t area = {coords->x1, coords->y1, coords->x1 + CHRONVS_PHONE_PHOTO_MAX_SIDE - 1,
                                    coords->y1 + CHRONVS_PHONE_PHOTO_MAX_SIDE - 1};
            lv_draw_img(ctx, &dsc, &area, &image);
            break;
        }
        case CHRONVS_FACE_WICON: {
            if (!face_weather.valid) return;
            const float half = e->size * WATCH_SCALE / 2;
            const lv_area_t box = {(lv_coord_t)lroundf(x - half), (lv_coord_t)lroundf(y - half),
                                   (lv_coord_t)lroundf(x + half), (lv_coord_t)lroundf(y + half)};
            lv_area_t visible;
            if (_lv_area_intersect(&visible, &box, ctx->clip_area))
                chronvs_ui_draw_weather_icon(ctx, &box, chronvs_weather_icon(face_weather.weather_code));
            break;
        }
        case CHRONVS_FACE_PHONE_GAUGE: {
            /* Track at a quarter opacity, then the battery clockwise from the top. */
            lv_draw_arc_dsc_t arc;
            lv_draw_arc_dsc_init(&arc);
            arc.color = lv_color_hex(e->color);
            arc.width = LV_MAX(1, CHRONVS_PX(e->extra));
            arc.rounded = 1;
            const lv_point_t center = {(lv_coord_t)lroundf(x), (lv_coord_t)lroundf(y)};
            const uint16_t radius = (uint16_t)lroundf(e->size * WATCH_SCALE);
            arc.opa = LV_OPA_30;
            lv_draw_arc(ctx, &arc, &center, radius, 0, 360);
            if (face_phone_battery > 0) {
                arc.opa = LV_OPA_COVER;
                const uint16_t end = (uint16_t)(270 + face_phone_battery * 360 / 100);
                lv_draw_arc(ctx, &arc, &center, radius, 270, face_phone_battery >= 100 ? 269 : end % 360);
            }
            break;
        }
        case CHRONVS_FACE_RING: draw_ring(ctx, x, y, e->size, e->color, (int)e->extra); break;
        case CHRONVS_FACE_DISK: draw_circle(ctx, x, y, e->size, e->color, e->color, 0); break;
        case CHRONVS_FACE_TICKS:
            for (int hour = 0; hour < 12; ++hour)
                draw_radial_line(ctx, x, y, e->size - e->extra, e->size, hour * 30.0f, e->color,
                                 hour % 3 ? 4 : 7);
            break;
        case CHRONVS_FACE_HANDS:
            draw_hand(ctx, x, y, 0, e->size * 0.62f, hour_angle, e->color, 10);
            draw_hand(ctx, x, y, 0, e->size, minute_angle, e->color, 6);
            if (e->extra >= 0)
                draw_hand(ctx, x, y, e->size * 0.15f, e->size, displayed_time.second * 6.0f, (uint32_t)e->extra, 2);
            draw_circle(ctx, x, y, 7, e->color, e->color, 0);
            break;
        case CHRONVS_FACE_HOUR_HAND:
            draw_hand(ctx, x, y, 0, e->size, hour_angle, e->color, (int)e->extra);
            break;
        case CHRONVS_FACE_MINUTE_HAND:
            draw_hand(ctx, x, y, 0, e->size, minute_angle, e->color, (int)e->extra);
            break;
        case CHRONVS_FACE_SECOND_HAND:
            draw_hand(ctx, x, y, e->size * 0.15f, e->size, displayed_time.second * 6.0f, e->color, (int)e->extra);
            break;
        default:
            break;
    }
}

static void draw_custom_face(lv_draw_ctx_t *ctx, const lv_area_t *coords, const chronvs_face_t *face) {
    lv_draw_rect_dsc_t background;
    lv_draw_rect_dsc_init(&background);
    background.bg_color = lv_color_hex(face->background);
    background.bg_opa = LV_OPA_COVER;
    lv_draw_rect(ctx, &background, coords);
    const float minutes = displayed_time.minute + displayed_time.second / 60.0f;
    const float hour_angle = fmodf(((displayed_time.hour % 12) + minutes / 60.0f) * 30.0f, 360.0f);
    const float minute_angle = fmodf(minutes * 6.0f, 360.0f);
    for (unsigned i = 0; i < face->count; ++i)
        draw_face_element(ctx, coords, &face->elements[i], hour_angle, minute_angle);
}

static void clock_draw_event(lv_event_t *event) {
    lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(event);
    lv_obj_t *object = lv_event_get_target(event);
    const lv_area_t *original_clip = ctx->clip_area;
    lv_area_t visible_clip = *original_clip;
    if (!visible_clock_clip(object, &visible_clip)) {
        return;
    }
    ctx->clip_area = &visible_clip;
    const lv_area_t *coords = &object->coords;
    const float cx = (coords->x1 + coords->x2) * 0.5f;
    const float cy = (coords->y1 + coords->y2) * 0.5f;
    const chronvs_face_t *custom_face = chronvs_watch_face_get();
    if (custom_face) {
        draw_custom_face(ctx, coords, custom_face);
        if (!time_known)
            draw_text(ctx, cx, cy - 100 * WATCH_SCALE, "AJUSTE A HORA", CHRONVS_FONT_16, COLOR_ORANGE, 160);
        ctx->clip_area = original_clip;
        return;
    }
    update_chapter_geometry(cx, cy, displayed_time.day);

    bool cached_background = false;
    cached_background = draw_cached_case(ctx, cx, cy);
    if (!cached_background) {
        /* The custom object clears its own background, including the corners. */
        lv_draw_rect_dsc_t background_dsc;
        lv_draw_rect_dsc_init(&background_dsc);
        background_dsc.bg_color = lv_color_hex(COLOR_BEZEL_DARK);
        background_dsc.bg_opa = LV_OPA_COVER;
        background_dsc.border_opa = LV_OPA_TRANSP;
        lv_draw_rect(ctx, &background_dsc, coords);
    }


    const float seconds = displayed_time.second;
    const float minutes = displayed_time.minute + seconds / 60.0f;
    const float hours = (displayed_time.hour % 12) + minutes / 60.0f;

    const float minute_angle = fmodf(minutes * 6.0f, 360.0f);
    const float hour_angle = fmodf(hours * 30.0f, 360.0f);
    const float weekday_angle = displayed_time.weekday * (360.0f / 7.0f) +
                                hours * (360.0f / (7.0f * 24.0f));

    if (!cached_background) draw_case_rings(ctx, cx, cy);
    draw_case_dates(ctx);
    draw_mother_disk(ctx, cx, cy, minute_angle, !cached_background);
    draw_minute_chapter(ctx);

    /* Fixed offsets preserve the former zero-minute composition without
     * orbital trigonometry. Only instrument hands move. The long minute hand
     * is drawn first so it passes behind these faces, leaving its tip visible. */
    static const point_f_t hour_offset = {0.0f, 66.0f};
    static const point_f_t weekday_offset = {-89.27080f, -32.49191f};
    static const point_f_t temperature_offset = {89.27080f, -32.49191f};

    draw_hour_dial(ctx, cx + hour_offset.x * WATCH_SCALE, cy + hour_offset.y * WATCH_SCALE, hour_angle);
    draw_weekday_dial(ctx, cx + weekday_offset.x * WATCH_SCALE, cy + weekday_offset.y * WATCH_SCALE,
                      weekday_angle, displayed_time.weekday, displayed_time.hour);
    draw_temperature_dial(ctx, cx + temperature_offset.x * WATCH_SCALE, cy + temperature_offset.y * WATCH_SCALE,
                          ambient_temperature_c);
    draw_date_marker(ctx, cx, cy);
    if (!time_known)
        draw_text(ctx, cx, cy - 100 * WATCH_SCALE, "AJUSTE A HORA", CHRONVS_FONT_16, COLOR_BEZEL_DARK, 160);
    ctx->clip_area = original_clip;
}

static void animation_timer_cb(lv_timer_t *timer) {
    (void)timer;
    chronvs_watch_app_refresh();
}

/* Phone battery, next Android alarm and next calendar event, for the faces. */
static void update_complications(void) {
    chronvs_phone_status_t status;
    const bool known = chronvs_phone_status_get(&status);
    face_phone_battery = known ? status.battery : -1;
    face_phone_alarm = -1;
    const int64_t local = chronvs_weather_local_epoch(&displayed_time);
    if (known && status.alarm_minute > 0 && local >= 0) {
        const int64_t now_minute = (local - 946684800LL) / 60; /* Since 2000-01-01, like the phone. */
        const int64_t ahead = status.alarm_minute - now_minute;
        if (ahead >= 0 && ahead < 24 * 60) face_phone_alarm = status.alarm_minute % (24 * 60);
    }
    face_event_valid = false;
    const time_t now = time(NULL);
    chronvs_phone_event_t event;
    for (unsigned i = 0; now > 0 && chronvs_phone_calendar_get(i, &event); ++i) {
        const int64_t end = (int64_t)event.start + (event.duration ? event.duration : 60);
        if (end <= now) continue;
        if ((int64_t)event.start > (int64_t)now + 24 * 3600) break;
        face_event = event;
        face_event_valid = true;
        break;
    }
}

void chronvs_watch_app_refresh(void) {
    if (!clock_face) return;
    if (chronvs_system_ui_display_is_off() || !lv_obj_is_visible(clock_face)) return;
    chronvs_time_t time;
    if (chronvs_Relogio_time(&time)) set_time(&time);
    chronvs_weather_snapshot_t weather = {0};
    chronvs_weather_get_snapshot(&weather);
    ambient_temperature_c = weather.valid ? weather.temperature_c : NAN;
    face_weather = weather;
    face_unread = chronvs_phone_notifications_unread();
    face_next_event = chronvs_Relogio_next_event();
    update_complications();
    lv_obj_invalidate(clock_face);
}

static lv_obj_t *create_watch_app(lv_obj_t *parent) {
    if (!ring_cache_line) ring_cache_line = lv_mem_alloc(DISPLAY_SIZE * sizeof(lv_color_t));
    clock_face = lv_obj_create(parent);
    lv_obj_remove_style_all(clock_face);
    lv_obj_set_size(clock_face, DISPLAY_SIZE, DISPLAY_SIZE);
    lv_obj_center(clock_face);
    lv_obj_clear_flag(clock_face, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(clock_face, clock_draw_event, LV_EVENT_DRAW_MAIN, NULL);

    animation_timer = lv_timer_create(animation_timer_cb, 1000, clock_face);
    lv_timer_pause(animation_timer);
    chronvs_system_ui_init(clock_face, animation_timer);
    return clock_face;
}

static void set_time(const chronvs_time_t *time) {
    if (!time->valid) return; /* Keep the last snapshot instead of a blank face. */
    time_known = true;

    /* Keep one snapshot for every draw slice and incidental redraw. */
    if (time->second == displayed_time.second &&
        time->minute == displayed_time.minute &&
        time->hour == displayed_time.hour &&
        time->day == displayed_time.day &&
        time->weekday == displayed_time.weekday &&
        time->month == displayed_time.month &&
        time->year == displayed_time.year) {
        return;
    }

    displayed_time = *time;
    /* Only explicit refresh requests invalidate the snapshot. */
}

static void show_watch_app(void) {
    lv_timer_pause(animation_timer);
    lv_obj_update_layout(clock_face);
    chronvs_watch_app_refresh();
}

static void hide_watch_app(void) {
    lv_timer_pause(animation_timer);
}

const chronvs_app_t chronvs_watch_app = {
    .id = "watch",
    .name = "Relogio",
    .create_icon = NULL,
    .launcher_visible = false,
    .create = create_watch_app,
    .on_show = show_watch_app,
    .on_hide = hide_watch_app,
};

CHRONVS_REGISTER_APP(chronvs_watch_app)
