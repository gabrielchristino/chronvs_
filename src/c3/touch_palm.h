/* Palm over the display: the CST816D has no palm report, but a hand over the
 * glass reads as one long contact whose point stays still in one axis and
 * wobbles 20-40 px in the other: y on 22/12/2026, x on 23/12/2026, so either
 * axis counts. A finger held still reads 0 x 0 (docs/interface.md); the chip
 * may call either a long press, so that gesture does not decide. A slow drag can stay inside those
 * spreads, and direction reversals do not tell them apart (palms on
 * 23/12/2026 had 0-1), so board.c acts on a palm only on the watch face,
 * where nobody drags slowly. The reversals stay in the log. Pure, so the PC
 * tests cover it. */
#pragma once

#include <stdbool.h>
#include <stdint.h>

enum {
    CHRONVS_PALM_MIN_MS = 600,    /* Taps and swipes take 100-400 ms (700 ms palms seen). */
    CHRONVS_PALM_MAX_STILL = 10,  /* Spread of the still axis (0-9 measured). */
    CHRONVS_PALM_MIN_WOBBLE = 15, /* Spread of the other: 21-38 measured for a palm, */
    CHRONVS_PALM_MAX_WOBBLE = 45, /* 0 for a held finger; a swipe goes further. */
    CHRONVS_PALM_TURN_PX = 4,     /* Hysteresis of a direction reversal. */
    CHRONVS_PALM_LONG_PRESS = 0x0C, /* CST816 gesture id. */
};

typedef struct {
    bool active, long_press, detected;
    uint32_t started_ms;
    uint16_t min_x, max_x, min_y, max_y;
    uint16_t turn_y;  /* Last extreme of y in the current direction. */
    int8_t direction; /* 0 until y moves CHRONVS_PALM_TURN_PX, then +1 or -1. */
    uint8_t turns;    /* Direction reversals in y (kept after the contact, for the log). */
} chronvs_palm_t;

/* One sample: contact (any finger reported), gesture id, raw coordinates (only
 * when valid) and the time. Returns true once per contact, when it becomes a palm. */
bool chronvs_palm_update(chronvs_palm_t *palm, bool contact, bool valid, uint8_t gesture,
                         unsigned x, unsigned y, uint32_t now_ms);
