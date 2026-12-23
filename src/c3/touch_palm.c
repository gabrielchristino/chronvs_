#include "c3/touch_palm.h"

static void track_turns(chronvs_palm_t *palm, unsigned y) {
    if (!palm->direction) {
        const int moved = (int)y - palm->turn_y;
        if (moved >= CHRONVS_PALM_TURN_PX || -moved >= CHRONVS_PALM_TURN_PX) {
            palm->direction = moved > 0 ? 1 : -1;
            palm->turn_y = (uint16_t)y;
        }
    } else if (palm->direction > 0 ? y > palm->turn_y : y < palm->turn_y) {
        palm->turn_y = (uint16_t)y;
    } else if ((palm->direction > 0 ? palm->turn_y - y : y - palm->turn_y) >= CHRONVS_PALM_TURN_PX) {
        palm->direction = (int8_t)-palm->direction;
        palm->turn_y = (uint16_t)y;
        if (palm->turns < UINT8_MAX) ++palm->turns;
    }
}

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
        if (palm->max_x < palm->min_x) palm->turn_y = (uint16_t)y; /* First valid sample. */
        else track_turns(palm, y);
        if (x < palm->min_x) palm->min_x = (uint16_t)x;
        if (x > palm->max_x) palm->max_x = (uint16_t)x;
        if (y < palm->min_y) palm->min_y = (uint16_t)y;
        if (y > palm->max_y) palm->max_y = (uint16_t)y;
    }
    if (palm->detected || palm->max_x < palm->min_x ||
        now_ms - palm->started_ms < CHRONVS_PALM_MIN_MS)
        return false;
    const unsigned sx = palm->max_x - palm->min_x, sy = palm->max_y - palm->min_y;
    const unsigned still = sx < sy ? sx : sy, wobble = sx < sy ? sy : sx;
    palm->detected = still <= CHRONVS_PALM_MAX_STILL && wobble >= CHRONVS_PALM_MIN_WOBBLE &&
                     wobble <= CHRONVS_PALM_MAX_WOBBLE;
    return palm->detected;
}
