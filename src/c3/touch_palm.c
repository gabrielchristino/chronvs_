#include "c3/touch_palm.h"

#include <stdlib.h>

static unsigned spread(const chronvs_touch_off_t *t) {
    if (t->max_x < t->min_x) return 0; /* No valid sample. */
    const unsigned sx = t->max_x - t->min_x, sy = t->max_y - t->min_y;
    return sx > sy ? sx : sy;
}

/* A contact ended: a short, still one is a tap, and a second tap close in
 * time and place is a double tap. */
static chronvs_touch_gesture_t released(chronvs_touch_off_t *t, uint32_t now_ms) {
    t->active = false;
    if (t->held || t->max_x < t->min_x || now_ms - t->started_ms > CHRONVS_TAP_MAX_MS ||
        spread(t) > CHRONVS_TAP_MAX_MOVE) {
        t->tap_armed = false;
        return CHRONVS_TOUCH_NONE;
    }
    const uint16_t x = (uint16_t)((t->min_x + t->max_x) / 2), y = (uint16_t)((t->min_y + t->max_y) / 2);
    if (t->tap_armed && now_ms - t->tap_ms <= CHRONVS_DOUBLE_TAP_MS &&
        abs((int)x - t->tap_x) <= CHRONVS_DOUBLE_TAP_PX && abs((int)y - t->tap_y) <= CHRONVS_DOUBLE_TAP_PX) {
        t->tap_armed = false;
        return CHRONVS_TOUCH_DOUBLE_TAP;
    }
    t->tap_armed = true;
    t->tap_ms = now_ms;
    t->tap_x = x;
    t->tap_y = y;
    return CHRONVS_TOUCH_NONE;
}

chronvs_touch_gesture_t chronvs_touch_off_update(chronvs_touch_off_t *t, bool contact, bool valid,
                                                 unsigned x, unsigned y, uint32_t now_ms) {
    if (!contact) return t->active ? released(t, now_ms) : CHRONVS_TOUCH_NONE;
    if (!t->active) {
        t->active = true;
        t->held = false;
        t->started_ms = now_ms;
        t->min_x = t->min_y = UINT16_MAX;
        t->max_x = t->max_y = 0;
    }
    if (valid) {
        if (x < t->min_x) t->min_x = (uint16_t)x;
        if (x > t->max_x) t->max_x = (uint16_t)x;
        if (y < t->min_y) t->min_y = (uint16_t)y;
        if (y > t->max_y) t->max_y = (uint16_t)y;
    }
    if (t->held || now_ms - t->started_ms < CHRONVS_HOLD_OFF_MS || spread(t) > CHRONVS_HOLD_MAX_MOVE)
        return CHRONVS_TOUCH_NONE;
    t->held = true;
    return CHRONVS_TOUCH_HOLD;
}

void chronvs_touch_off_disarm(chronvs_touch_off_t *t) { t->tap_armed = false; }
