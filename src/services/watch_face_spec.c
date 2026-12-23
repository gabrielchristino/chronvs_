#include "services/watch_face_spec.h"

#include <stdlib.h>
#include <string.h>

static const char *const kinds[CHRONVS_FACE_KINDS] = {
    "time", "hour", "min", "sec", "date", "wday", "day", "month", "year", "temp",
    "range", "wicon", "alarm", "unread", "text", "ring", "disk", "ticks", "hands",
    "hhand", "mhand", "shand", "photo", "pbat", "pbatarc", "palarm", "event", "etitle",
};

bool chronvs_face_kind_is_text(uint8_t kind) {
    if (kind == CHRONVS_FACE_PHONE_BATTERY || kind == CHRONVS_FACE_PHONE_ALARM ||
        kind == CHRONVS_FACE_EVENT || kind == CHRONVS_FACE_EVENT_TITLE) return true;
    return kind <= CHRONVS_FACE_LABEL && kind != CHRONVS_FACE_WICON;
}

bool chronvs_face_kind_is_numeric(uint8_t kind) {
    switch (kind) {
        case CHRONVS_FACE_TIME: case CHRONVS_FACE_HOUR: case CHRONVS_FACE_MINUTE:
        case CHRONVS_FACE_SECOND: case CHRONVS_FACE_DAY: case CHRONVS_FACE_YEAR:
        case CHRONVS_FACE_TEMP: case CHRONVS_FACE_ALARM: case CHRONVS_FACE_UNREAD:
        case CHRONVS_FACE_PHONE_ALARM: case CHRONVS_FACE_EVENT: /* pbat: the big digits lack "%". */
            return true;
        default:
            return false;
    }
}

static bool hex_digit(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

bool chronvs_face_parse_color(const char *text, uint32_t *color) {
    for (int i = 0; i < 6; ++i)
        if (!hex_digit(text[i])) return false;
    if (text[6]) return false;
    *color = (uint32_t)strtoul(text, NULL, 16);
    return true;
}

/* Whole decimal number in [min, max]; false otherwise. */
static bool parse_number(const char *text, long min, long max, long *out) {
    if (!*text) return false;
    char *end;
    const long value = strtol(text, &end, 10);
    if (*end || value < min || value > max) return false;
    *out = value;
    return true;
}

/* One item, split in place at its commas. */
static bool parse_element(char *item, chronvs_face_element_t *element) {
    char *field[6] = {0};
    unsigned count = 0;
    for (char *p = item;;) {
        if (count == 6) return false; /* The text of "text" may not hold commas. */
        field[count++] = p;
        char *comma = strchr(p, ',');
        if (!comma) break;
        *comma = '\0';
        p = comma + 1;
    }
    if (count < 5) return false;
    int kind = -1;
    for (int i = 0; i < CHRONVS_FACE_KINDS; ++i)
        if (!strcmp(field[0], kinds[i])) kind = i;
    if (kind < 0) return false;
    long x, y, size;
    uint32_t color;
    const bool text = chronvs_face_kind_is_text((uint8_t)kind);
    if (!parse_number(field[1], 0, 412, &x) || !parse_number(field[2], 0, 412, &y) ||
        !parse_number(field[3], 1, text ? 5 : 206, &size) || !chronvs_face_parse_color(field[4], &color))
        return false;
    *element = (chronvs_face_element_t){.kind = (uint8_t)kind, .size = (uint8_t)size,
                                        .x = (int16_t)x, .y = (int16_t)y, .color = color, .extra = -1};
    const char *extra = count > 5 ? field[5] : NULL;
    long number;
    switch (kind) {
        case CHRONVS_FACE_LABEL:
            if (!extra || !*extra || strlen(extra) >= CHRONVS_FACE_TEXT) return false;
            strcpy(element->text, extra);
            break;
        case CHRONVS_FACE_PHONE_GAUGE:
            element->extra = 6;
            if (extra && !parse_number(extra, 1, 40, &number)) return false;
            if (extra) element->extra = (int32_t)number;
            break;
        case CHRONVS_FACE_RING:
            element->extra = 2;
            if (extra && !parse_number(extra, 1, 40, &number)) return false;
            if (extra) element->extra = (int32_t)number;
            break;
        case CHRONVS_FACE_TICKS:
            element->extra = 12;
            if (extra && !parse_number(extra, 2, 80, &number)) return false;
            if (extra) element->extra = (int32_t)number;
            break;
        case CHRONVS_FACE_HOUR_HAND:
        case CHRONVS_FACE_MINUTE_HAND:
        case CHRONVS_FACE_SECOND_HAND:
            element->extra = kind == CHRONVS_FACE_HOUR_HAND ? 10 : kind == CHRONVS_FACE_MINUTE_HAND ? 6 : 2;
            if (extra && !parse_number(extra, 1, 24, &number)) return false;
            if (extra) element->extra = (int32_t)number;
            break;
        case CHRONVS_FACE_PHOTO:
            if (!extra || !parse_number(extra, 1, 2147483647L, &number)) return false;
            element->extra = (int32_t)number;
            break;
        case CHRONVS_FACE_HANDS:
            if (extra) {
                uint32_t seconds;
                if (!chronvs_face_parse_color(extra, &seconds)) return false;
                element->extra = (int32_t)seconds;
            }
            break;
        default:
            break;
    }
    return true;
}

unsigned chronvs_face_parse(const char *spec, uint32_t background, chronvs_face_t *face) {
    face->background = background;
    face->count = 0;
    char item[96];
    for (const char *p = spec; p && *p && face->count < CHRONVS_FACE_MAX;) {
        const char *end = strchr(p, ';');
        const size_t length = end ? (size_t)(end - p) : strlen(p);
        if (length && length < sizeof(item)) {
            memcpy(item, p, length);
            item[length] = '\0';
            if (parse_element(item, &face->elements[face->count])) ++face->count;
        }
        p = end ? end + 1 : NULL;
    }
    return face->count;
}
