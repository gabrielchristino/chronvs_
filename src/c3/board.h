#pragma once

#include <stdbool.h>
#include <stdint.h>

/* ESP32-2424S012C hardware: GC9A01 display on SPI, CST816D touch on I2C,
 * backlight PWM and the BOOT button. Pins and timings are in board.c and
 * docs/esp32-2424s012c.md. LVGL task only. */

/* Starts the panel and touch, lv_init(), and registers the display (60-row
 * DMA strip, synchronous flush) and the pointer input. */
void chronvs_c3_board_init(void);
/* Backlight 0..100 %. 0 also pauses LVGL rendering and puts the panel to
 * sleep; leaving 0 wakes it and redraws the whole screen at once. */
void chronvs_c3_backlight(unsigned percent);
/* Automatic light sleep: ESP-IDF turns every pin into a floating input for
 * each nap; this keeps the board's pins as they are. Call once, after init. */
void chronvs_c3_board_keep_pins(void);
/* BOOT button (GPIO 9) held down; the main loop treats it as activity. */
bool chronvs_c3_boot_pressed(void);
/* Desligar: panel off and deep sleep; a touch wakes the watch, which then
 * boots again. Does not return. */
void chronvs_c3_board_power_off(void) __attribute__((noreturn));
/* Same deep sleep, also woken by the RTC timer after seconds (sleep schedule). */
void chronvs_c3_board_sleep_for(uint32_t seconds) __attribute__((noreturn));
/* True when this boot came from that timer: the display starts off. */
bool chronvs_c3_board_timer_wake(void);
