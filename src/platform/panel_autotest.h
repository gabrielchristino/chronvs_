#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Automatic tray test, only in the esp32_2424s012c_panel_test build
 * (CHRONVS_PANEL_AUTOTEST): replays opening, closing and cancelling both
 * trays and reports the result on the serial port. Without the flag these
 * calls compile to nothing. LVGL task only. */
#ifdef CHRONVS_PANEL_AUTOTEST
typedef struct { bool running; unsigned completed, failed, total; } chronvs_panel_test_status_t;
void chronvs_panel_autotest_init(void);
void chronvs_panel_autotest_poll(void);
chronvs_panel_test_status_t chronvs_panel_autotest_status(void);
#else
static inline void chronvs_panel_autotest_init(void) {}
static inline void chronvs_panel_autotest_poll(void) {}
#endif
