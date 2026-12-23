/* Palm over the display: the CST816D has no palm report, but a hand over the
 * glass reads as one long contact whose point stays still in one axis and
 * wobbles 20-30 px in the other, with the chip's "slide" gesture. A finger
 * held still reads 0 x 0 with the chip's long-press gesture (measured on
 * 22/12/2026, docs/interface.md). A slow drag can stay inside those
 * spreads, but it moves one way; the palm's point goes back and forth, so a
 * palm also needs direction reversals in the wobbling axis. Pure, so the PC
 * tests cover it. */
#pragma once

#include <stdbool.h>
#include <stdint.h>

enum {
    CHRONVS_PALM_MIN_MS = 1000,   /* Longer than any tap or swipe. */
    CHRONVS_PALM_MAX_STILL = 8,   /* Raw x spread of a palm (0-5 measured). */
    CHRONVS_PALM_MIN_WOBBLE = 15, /* Raw y spread: 21-30 measured for a palm, */
    CHRONVS_PALM_MAX_WOBBLE = 45, /* 0 for a held finger; a slow scroll goes further. */
    CHRONVS_PALM_TURN_PX = 4,     /* Hysteresis of a direction reversal. */
    CHRONVS_PALM_MIN_TURNS = 2,   /* Reversals in y: 0 for a drag, more for a palm. */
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
