#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "c3/phone_photo_protocol.h"

/* Notification pictures kept in the "photos" flash partition: one 140 KiB
 * slot per picture (five, the sixth keeps the watch-face photo), holding the received JPEG (24 KiB) and its
 * decoded RGB565 pixels (LVGL byte order, up to 240 x 240). The slot table lives in RAM, like the
 * notifications, so pictures are forgotten on reboot. The pixels are drawn
 * straight from memory-mapped flash: showing a picture costs no heap. */

/* NimBLE host task: a parsed chronvs-img line. Stores chunks in flash and
 * queues the JPEG for decoding once complete. */
void chronvs_phone_photo_receive(chronvs_photo_line_kind_t kind, const chronvs_phone_photo_line_t *line);

/* Main task. Changes when a decoded picture becomes available. */
uint32_t chronvs_phone_photo_revision(void);
/* Maps the picture of notification id; NULL if there is none. Keeps only one
 * mapping: a new call, or chronvs_phone_photo_unmap(), releases the last. The
 * mapped slot is not reused while mapped. */
const void *chronvs_phone_photo_map(int32_t id, uint16_t *width, uint16_t *height);
void chronvs_phone_photo_unmap(void);
/* The notification was deleted on the watch: free its slot early. */
void chronvs_phone_photo_forget(int32_t id);
/* Main task. The watch-face photo (240 x 240 RGB565, LVGL byte order) when the
 * one kept in the last slot has this id, else NULL. It stays mapped for the
 * face and survives reboots; chronvs_phone_photo_revision() changes when a
 * new one is decoded. */
const void *chronvs_phone_photo_background(uint32_t id);
/* Any task. A picture is arriving: the link asks for its fast interval
 * meanwhile (23/12/2026: 24 KiB took 30 s at the slow one). */
bool chronvs_phone_photo_receiving(void);
