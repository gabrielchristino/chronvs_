#include "c3/touch_palm.h"

bool chronvs_palm_update(chronvs_palm_t *palm, bool contact, bool valid, uint8_t gesture,
                         unsigned x, unsigned y, uint32_t now_ms) {
    if (!contact) {
        palm->active = false;
        return false;
    }
    if (!palm->active) {
        *palm = (chronvs_palm_t){.active = true, .started_ms = now_ms,
                                 .min_x = UINT16_MAX, .min_y = UINT16_MAX};
    }
    if (gesture == CHRONVS_PALM_LONG_PRESS) palm->long_press = true;
    if (valid) {
        if (x < palm->min_x) palm->min_x = (uint16_t)x;
        if (x > palm->max_x) palm->max_x = (uint16_t)x;
        if (y < palm->min_y) palm->min_y = (uint16_t)y;
        if (y > palm->max_y) palm->max_y = (uint16_t)y;
    }
    if (palm->detected || palm->long_press || palm->max_x < palm->min_x ||
        now_ms - palm->started_ms < CHRONVS_PALM_MIN_MS)
        return false;
    const unsigned still = palm->max_x - palm->min_x, wobble = palm->max_y - palm->min_y;
    palm->detected = still <= CHRONVS_PALM_MAX_STILL && wobble >= CHRONVS_PALM_MIN_WOBBLE &&
                     wobble <= CHRONVS_PALM_MAX_WOBBLE;
    return palm->detected;
}
