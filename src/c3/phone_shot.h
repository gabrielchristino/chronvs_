#pragma once

/* Screenshot for the Gadgetbridge Chronvs fork (format in
 * c3/phone_sync_protocol.h). The main task redraws the whole screen once and
 * the display flush hands every row to the encoder, which keeps it
 * compressed in 2 KB blocks (32 KB at most); the Bluetooth task then sends
 * it a few lines per turn, so the interface does not wait for the link. */

#include <stdbool.h>
#include <stdint.h>

#include "lvgl.h"

/* Bluetooth task: the phone asked for a screenshot. */
void chronvs_phone_shot_request(void);
/* Main task. */
void chronvs_phone_shot_poll(void);
/* Display flush (main task): a strip being sent to the panel. */
void chronvs_phone_shot_tap(const lv_area_t *area, const lv_color_t *data);
/* Bluetooth task: writes some of a ready screenshot. False when refused. */
typedef bool (*chronvs_phone_shot_write_t)(uint16_t connection, const char *line);
bool chronvs_phone_shot_send(uint16_t connection, chronvs_phone_shot_write_t write);
