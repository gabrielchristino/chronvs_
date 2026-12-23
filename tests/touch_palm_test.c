/* Palm detector against contacts recorded on the watch (22/12/2026). */
#include "c3/touch_palm.h"

#include <stdio.h>

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

/* A contact of duration_ms sampled every 20 ms; x and y swing across their spread. */
static bool contact(unsigned duration_ms, unsigned spread_x, unsigned spread_y, uint8_t gesture) {
    chronvs_palm_t palm = {0};
    bool hit = false;
    for (unsigned t = 0; t <= duration_ms; t += 20) {
        const unsigned step = t / 20;
        const unsigned x = 120 + (step % 2 ? spread_x : 0), y = 120 + (step % 3 == 1 ? spread_y : 0);
        hit |= chronvs_palm_update(&palm, true, true, t > 300 ? gesture : 0, x, y, t);
    }
    chronvs_palm_update(&palm, false, false, 0, 0, 0, duration_ms + 20);
    CHECK(!palm.active);
    return hit;
}

int main(void) {
    /* Palms: 1480 ms 0x21, 2300 ms 0x25, 2720 ms 0x30, 3380 ms 5x23, slide gesture. */
    CHECK(contact(1480, 0, 21, 1));
    CHECK(contact(2300, 0, 25, 1));
    CHECK(contact(2720, 0, 30, 1));
    CHECK(contact(3380, 5, 23, 1));
    /* Fingers held still: 3180-3680 ms, 0 x 0, long-press gesture. */
    CHECK(!contact(3180, 0, 0, CHRONVS_PALM_LONG_PRESS));
    CHECK(!contact(3680, 0, 0, CHRONVS_PALM_LONG_PRESS));
    /* The chip called a palm (9 x 30, 860 ms) a long press on 23/12/2026. */
    CHECK(contact(860, 9, 30, CHRONVS_PALM_LONG_PRESS));
    /* Palms of 23/12/2026 wobbled in x: 38 x 0 (1360 ms), 25 x 0 (700 ms). */
    CHECK(contact(1360, 38, 0, 1));
    CHECK(contact(700, 25, 0, 1));
    CHECK(!contact(500, 25, 0, 1));
    /* Taps and swipes: short. */
    CHECK(!contact(200, 1, 56, 1));
    CHECK(!contact(610, 149, 1, 4));
    CHECK(!contact(130, 0, 0, 0));
    /* A long drag moves too far, a sideways one in x. */
    CHECK(!contact(1500, 2, 120, 1));
    CHECK(!contact(1500, 60, 20, 3));
    CHECK(!contact(1280, 31, 45, 2)); /* Rolling hand, both axes: not caught. */
    CHECK(!contact(320, 92, 5, 3));   /* Swipes on the watch face. */
    /* A slow drag inside the spreads reads as a palm (30 px in 1.5 s): the
     * watch acts on palms only on the watch face (board.c). */
    {
        chronvs_palm_t drag = {0};
        bool hit = false;
        for (unsigned t = 0; t <= 1500; t += 20) hit |= chronvs_palm_update(&drag, true, true, 1, 120, 100 + t / 50, t);
        CHECK(hit && drag.turns == 0);
    }
    /* Palms of 23/12/2026: the point rolls one way (2 x 35, 0-1 reversals). */
    {
        chronvs_palm_t p = {0};
        bool hit = false;
        for (unsigned t = 0; t <= 1800; t += 20) hit |= chronvs_palm_update(&p, true, true, 4, 120 + t / 900, 100 + t * 35 / 1800, t);
        CHECK(hit);
    }
    /* Once per contact. */
    chronvs_palm_t palm = {0};
    int hits = 0;
    for (unsigned t = 0; t <= 3000; t += 20) hits += chronvs_palm_update(&palm, true, true, 1, 120, 120 + (t / 20 % 2) * 25, t);
    CHECK(hits == 1);
    if (failures) return 1;
    puts("Palm tests passed");
    return 0;
}
