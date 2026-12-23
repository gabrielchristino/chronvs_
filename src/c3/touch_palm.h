/* Gestures that turn the display off on the watch face (docs/interface.md):
 * holding the glass for CHRONVS_HOLD_OFF_MS and a double tap. A palm was
 * tried first, but the CST816D reports only one point and no contact area:
 * the same palm read as a wobble in y, in x, or as a still point exactly
 * like a held finger (22-23/12/2026). Holding covers both a palm and a
 * finger. Pure, so the PC tests cover it. */
#pragma once

#include <stdbool.h>
#include <stdint.h>

enum {
    CHRONVS_HOLD_OFF_MS = 3000, /* Past the 600 ms that shows the seconds. */
    CHRONVS_HOLD_MAX_MOVE = 45, /* Raw spread of a held palm (0-45 measured). */
    CHRONVS_TAP_MAX_MS = 300,   /* A tap: short and still. */
    CHRONVS_TAP_MAX_MOVE = 12,
    CHRONVS_DOUBLE_TAP_MS = 400, /* From the first release to the second. */
    CHRONVS_DOUBLE_TAP_PX = 40,  /* Between the two taps. */
};

typedef enum {
    CHRONVS_TOUCH_NONE,
    CHRONVS_TOUCH_HOLD,       /* Once per contact, after CHRONVS_HOLD_OFF_MS. */
    CHRONVS_TOUCH_DOUBLE_TAP, /* At the second release. */
} chronvs_touch_gesture_t;

typedef struct {
    bool active, held, tap_armed;
    uint32_t started_ms, tap_ms;
    uint16_t min_x, max_x, min_y, max_y, tap_x, tap_y;
} chronvs_touch_off_t;

/* One sample: contact (any finger reported), raw coordinates (only when
 * valid) and the time. */
chronvs_touch_gesture_t chronvs_touch_off_update(chronvs_touch_off_t *touch, bool contact, bool valid,
                                                 unsigned x, unsigned y, uint32_t now_ms);
/* Forget a first tap (the one that woke the display does not count). */
void chronvs_touch_off_disarm(chronvs_touch_off_t *touch);
