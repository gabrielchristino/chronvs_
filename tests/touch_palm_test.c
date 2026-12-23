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
    /* Even with a wobble, a long press is a finger. */
    CHECK(!contact(2000, 0, 25, CHRONVS_PALM_LONG_PRESS));
    /* Taps and swipes: short. */
    CHECK(!contact(200, 1, 56, 1));
    CHECK(!contact(610, 149, 1, 4));
    CHECK(!contact(130, 0, 0, 0));
    /* A long drag moves too far, a sideways one in x. */
    CHECK(!contact(1500, 2, 120, 1));
    CHECK(!contact(1500, 60, 20, 3));
    /* A slow drag stays inside the spreads but moves one way: 30 px in 1.5 s,
     * also with 2 px of jitter on every other sample (below the hysteresis). */
    for (int jitter = 0; jitter <= 2; jitter += 2) {
        chronvs_palm_t drag = {0};
        bool hit = false;
        for (unsigned t = 0; t <= 1500; t += 20)
            hit |= chronvs_palm_update(&drag, true, true, 1, 120, 100 + t / 50 - (t / 20 % 2) * jitter, t);
        CHECK(!hit);
        CHECK(drag.turns == 0);
    }
    /* Back and forth once is not enough; twice is a palm. */
    {
        static const unsigned once[] = {100, 120, 100, 100}, twice[] = {100, 120, 100, 120};
        chronvs_palm_t a = {0}, b = {0};
        bool hit_a = false, hit_b = false;
        for (unsigned t = 0; t <= 1600; t += 20) {
            hit_a |= chronvs_palm_update(&a, true, true, 1, 120, once[t / 400 < 4 ? t / 400 : 3], t);
            hit_b |= chronvs_palm_update(&b, true, true, 1, 120, twice[t / 400 < 4 ? t / 400 : 3], t);
        }
        CHECK(a.turns == 1 && !hit_a);
        CHECK(b.turns >= 2 && hit_b);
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
