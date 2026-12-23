#pragma once

/* Watch faces sent by the phone (docs/watch-faces.md). A face is a background
 * colour and up to CHRONVS_FACE_MAX elements, one per ";"-separated item of
 * "kind,x,y,size,color[,extra]":
 *   x, y   centre in the 412 px reference (0-412), as CHRONVS_PX;
 *   size   1-5 for text (14, 20, 28 px, or 60 and 80 px digits), a radius for shapes;
 *   color  RRGGBB;
 *   extra  text for "text", a stroke width for "ring", a tick length for
 *          "ticks", the seconds-hand colour (RRGGBB) for "hands", a width
 *          for "hhand", "mhand" and "shand" (all optional); for "photo",
 *          required, the id of the photo sent as chronvs-bg.
 * Unknown kinds and malformed items are skipped, so a newer app can add
 * kinds without breaking an older watch. Pure, so the PC tests cover it. */

#include <stdbool.h>
#include <stdint.h>

enum {
    CHRONVS_FACE_MAX = 16,
    CHRONVS_FACE_TEXT = 24,   /* Static text, with its terminator. */
    CHRONVS_FACE_SPEC = 1024, /* Element string, with its terminator. */
    CHRONVS_FACE_NAME = 24,
};

typedef enum {
    CHRONVS_FACE_TIME,   /* 09:41 */
    CHRONVS_FACE_HOUR,   /* 09 */
    CHRONVS_FACE_MINUTE, /* 41 */
    CHRONVS_FACE_SECOND, /* 07, refreshed while the face is held */
    CHRONVS_FACE_DATE,   /* 23 DEZ */
    CHRONVS_FACE_WEEKDAY, /* QUA */
    CHRONVS_FACE_DAY,    /* 23 */
    CHRONVS_FACE_MONTH,  /* DEZ */
    CHRONVS_FACE_YEAR,   /* 2026 */
    CHRONVS_FACE_TEMP,   /* 24°, or -- without a reading */
    CHRONVS_FACE_RANGE,  /* 18° / 29° */
    CHRONVS_FACE_WICON,  /* Weather symbol; size is the box side */
    CHRONVS_FACE_ALARM,  /* Next alarm or reminder, 07:00; empty when none */
    CHRONVS_FACE_UNREAD, /* Unread notifications; empty when none */
    CHRONVS_FACE_LABEL,  /* "text": static text */
    CHRONVS_FACE_RING,   /* Circle outline */
    CHRONVS_FACE_DISK,   /* Filled circle */
    CHRONVS_FACE_TICKS,  /* 12 hour marks */
    CHRONVS_FACE_HANDS,  /* Hour and minute hands, size = minute length */
    CHRONVS_FACE_HOUR_HAND,   /* One hand each, size = its length */
    CHRONVS_FACE_MINUTE_HAND,
    CHRONVS_FACE_SECOND_HAND,
    CHRONVS_FACE_PHOTO,  /* The whole screen from the watch-face photo; color fills it while missing */
    /* Complications, from the phone (since v0.5.14). */
    CHRONVS_FACE_PHONE_BATTERY, /* "pbat": 82%; empty when unknown */
    CHRONVS_FACE_PHONE_GAUGE,   /* "pbatarc": arc of the phone battery, size = radius, extra = width */
    CHRONVS_FACE_PHONE_ALARM,   /* "palarm": next Android alarm in 24 h, 07:00; empty when none */
    CHRONVS_FACE_EVENT,         /* "event": start of the next phone calendar event in 24 h, 14:30 */
    CHRONVS_FACE_EVENT_TITLE,   /* "etitle": its title, shortened */
    CHRONVS_FACE_KINDS,
} chronvs_face_kind_t;

typedef struct {
    uint8_t kind, size;
    int16_t x, y;
    uint32_t color;
    int32_t extra; /* Width, length or colour; -1 when absent. */
    char text[CHRONVS_FACE_TEXT];
} chronvs_face_element_t;

typedef struct {
    uint32_t background;
    uint8_t count;
    chronvs_face_element_t elements[CHRONVS_FACE_MAX];
} chronvs_face_t;

/* Parses the element string; returns the number of elements kept. */
unsigned chronvs_face_parse(const char *spec, uint32_t background, chronvs_face_t *face);
/* RRGGBB, no prefix; false otherwise. */
bool chronvs_face_parse_color(const char *text, uint32_t *color);
/* Size 1-5 of a text element is a font; kinds drawn as text say true. */
bool chronvs_face_kind_is_text(uint8_t kind);
/* The 60 and 80 px fonts hold only digits, ":", "-" and "°". */
bool chronvs_face_kind_is_numeric(uint8_t kind);
