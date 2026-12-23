/* Hold and double tap that turn the display off on the watch face. */
#include "c3/touch_palm.h"

#include <stdio.h>

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

/* A contact from start_ms for duration_ms, sampled every 20 ms, swinging
 * across spread_x x spread_y; returns the gesture it produced, if any. */
static chronvs_touch_gesture_t contact(chronvs_touch_off_t *t, uint32_t start_ms, unsigned duration_ms,
                                       unsigned x, unsigned y, unsigned spread_x, unsigned spread_y) {
    chronvs_touch_gesture_t seen = CHRONVS_TOUCH_NONE, g;
    for (unsigned dt = 0; dt <= duration_ms; dt += 20) {
        const unsigned step = dt / 20;
        g = chronvs_touch_off_update(t, true, true, x + (step % 2 ? spread_x : 0), y + (step % 3 == 1 ? spread_y : 0),
                                     start_ms + dt);
        if (g != CHRONVS_TOUCH_NONE) seen = g;
    }
    g = chronvs_touch_off_update(t, false, false, 0, 0, start_ms + duration_ms + 20);
    if (g != CHRONVS_TOUCH_NONE) seen = g;
    return seen;
}

int main(void) {
    chronvs_touch_off_t t = {0};
    /* Palms of 22-23/12/2026 held past 3 s: still (0 x 0, as a held finger),
     * wobbling in y (0 x 30) or in x (38 x 0); 2.4 s is not enough. */
    CHECK(contact(&t, 0, 3100, 120, 120, 0, 0) == CHRONVS_TOUCH_HOLD);
    CHECK(contact(&t, 10000, 3400, 120, 120, 0, 30) == CHRONVS_TOUCH_HOLD);
    CHECK(contact(&t, 20000, 3400, 120, 120, 38, 0) == CHRONVS_TOUCH_HOLD);
    CHECK(contact(&t, 30000, 2400, 120, 120, 0, 0) == CHRONVS_TOUCH_NONE);
    /* Once per contact. */
    {
        int holds = 0;
        for (unsigned ms = 0; ms <= 6000; ms += 20)
            holds += chronvs_touch_off_update(&t, true, true, 120, 120, 40000 + ms) == CHRONVS_TOUCH_HOLD;
        chronvs_touch_off_update(&t, false, false, 0, 0, 46020);
        CHECK(holds == 1);
    }
    /* A slow drag across the face moves too far. */
    CHECK(contact(&t, 50000, 3500, 120, 60, 0, 120) == CHRONVS_TOUCH_NONE);
    /* Double tap: two short taps, 250 ms apart, close together. */
    CHECK(contact(&t, 60000, 100, 120, 120, 0, 0) == CHRONVS_TOUCH_NONE);
    CHECK(contact(&t, 60350, 100, 130, 125, 2, 0) == CHRONVS_TOUCH_DOUBLE_TAP);
    /* A third tap starts over. */
    CHECK(contact(&t, 60700, 100, 130, 125, 0, 0) == CHRONVS_TOUCH_NONE);
    /* Too slow, too far apart, or a swipe in between: no double tap. */
    CHECK(contact(&t, 70000, 100, 120, 120, 0, 0) == CHRONVS_TOUCH_NONE);
    CHECK(contact(&t, 70700, 100, 120, 120, 0, 0) == CHRONVS_TOUCH_NONE);
    CHECK(contact(&t, 80000, 100, 40, 120, 0, 0) == CHRONVS_TOUCH_NONE);
    CHECK(contact(&t, 80300, 100, 200, 120, 0, 0) == CHRONVS_TOUCH_NONE);
    CHECK(contact(&t, 90000, 100, 120, 120, 0, 0) == CHRONVS_TOUCH_NONE);
    CHECK(contact(&t, 90200, 200, 120, 120, 90, 0) == CHRONVS_TOUCH_NONE);
    CHECK(contact(&t, 90500, 100, 120, 120, 0, 0) == CHRONVS_TOUCH_NONE);
    /* The tap that woke the display does not count. */
    CHECK(contact(&t, 100000, 100, 120, 120, 0, 0) == CHRONVS_TOUCH_NONE);
    chronvs_touch_off_disarm(&t);
    CHECK(contact(&t, 100300, 100, 120, 120, 0, 0) == CHRONVS_TOUCH_NONE);
    /* A long press is not a tap. */
    CHECK(contact(&t, 110000, 700, 120, 120, 0, 0) == CHRONVS_TOUCH_NONE);
    CHECK(contact(&t, 110900, 100, 120, 120, 0, 0) == CHRONVS_TOUCH_NONE);
    if (failures) return 1;
    puts("Touch-off tests passed");
    return 0;
}
