#pragma once

#include <stdbool.h>
#include "c3/sleep_plan.h"

/* Sleep schedule (Ajustes > Sono, or the Gadgetbridge Chronvs app): inside
 * the window, whenever the display goes off, the watch ends Bluetooth and
 * deep-sleeps until the end of the window, or until shortly before an alarm
 * or reminder. A touch wakes it as after "Desligar"; the display then goes
 * off after 15 s and the watch sleeps again. No Bluetooth window opens while
 * it waits with the display off, so no notification arrives. Main task. */
void chronvs_sleep_init(void);
void chronvs_sleep_poll(void);
chronvs_sleep_plan_t chronvs_sleep_get(void);
/* Saves and applies; false if invalid or the NVS write fails. */
bool chronvs_sleep_set(const chronvs_sleep_plan_t *plan);
/* Increments on every change, link mode included, for the phone app sync. */
uint32_t chronvs_sleep_serial(void);
/* Ajustes > Conexao: saved in NVS, applied at once; false if not saved. */
chronvs_link_mode_t chronvs_link_mode(void);
bool chronvs_link_mode_set(chronvs_link_mode_t mode);
/* True inside the window with a valid clock. */
bool chronvs_sleep_night(void);
