#pragma once
#include "lvgl.h"

/* Timer and alarm pages of the Relogio app, drawn on one surface above the
 * stopwatch, which Relogio_app.c owns. Page 0 = stopwatch (surface hidden),
 * 1 = timer, 2 = alarms (list, detail, and the hour -> minute -> days steps
 * that create an alarm). LVGL task only. */

/* Builds the surface inside a new Relogio screen and resets the state. */
void chronvs_Relogio_pages_init(lv_obj_t *parent);
/* Shows page 0..2; the alarm page opens on its list. */
void chronvs_Relogio_pages_show(unsigned page);
/* Relogio timer tick: redraws what changed (countdown, phone alarms). Does
 * nothing while the display is off. */
void chronvs_Relogio_pages_refresh(void);
/* Swipe to the right: goes back one step inside the alarm page. False on
 * the timer page or the alarm list, where Relogio returns to the launcher. */
bool chronvs_Relogio_pages_back(void);
/* True while an alarm is being created or its detail is open. */
bool chronvs_Relogio_pages_editing(void);
/* Decided at press time: false when the contact starts on a scrolled alarm
 * list, so scrolling back to the top cannot also leave the page. */
bool chronvs_Relogio_pages_can_swipe_back(lv_obj_t *target);
/* True on the hour/minute/days steps, except on the arc, which owns its drag. */
bool chronvs_Relogio_pages_can_swipe_vertical(lv_obj_t *target);
/* Vertical swipe on the creation steps: +1 advances, -1 goes back. False
 * when the swipe does not belong to these steps. */
bool chronvs_Relogio_pages_vertical(int direction);
