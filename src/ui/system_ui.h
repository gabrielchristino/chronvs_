#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "lvgl.h"

/* Adds touch gestures, brightness settings and display inactivity control. */
void chronvs_system_ui_init(lv_obj_t *touch_surface,
                            lv_timer_t *animation_timer);

/* True while the backlight is off and the clock should not be rendered. */
bool chronvs_system_ui_display_is_off(void);
bool chronvs_system_ui_display_is_active(void);
/* Turns the backlight off now, as the inactivity timeout would. */
void chronvs_system_ui_display_sleep(void);

/* Lets apps reset the inactivity timer and wake a dimmed display. */
void chronvs_system_ui_notify_activity(void);
/* Find my watch: wakes the display at full light with the screen blinking;
 * a tap closes it and stops the request. UI task only. */
void chronvs_system_ui_beacon(bool on);
bool chronvs_system_ui_beacon_active(void);
/* Light (0 ECO, 35, 50, 75, 100) and screen time (0 15 s, 1 30 s, 2 always
 * on) for the phone app; the serial grows on every change made on the watch. */
uint32_t chronvs_system_ui_settings(uint8_t *light, uint8_t *power);
/* From the phone app; -1 leaves a value as it is. UI task only. */
void chronvs_system_ui_apply_settings(int light, int power);

/* Sleep schedule: inside the window the display dims after 8 s and goes
 * off after 15 s whatever the profile. */
void chronvs_system_ui_set_night(bool night);

#ifdef CHRONVS_PANEL_AUTOTEST
/* Read-only state for the isolated scripted-gesture test. */
typedef struct { int16_t y; bool hidden, eco; uint8_t brightness, profile; } chronvs_ui_panel_probe_t;
chronvs_ui_panel_probe_t chronvs_system_ui_panel_probe(void);
#endif
