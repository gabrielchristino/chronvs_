#pragma once

/* The watch face chosen on the phone (docs/watch-faces.md), kept in NVS
 * (chronvs_face: name, bg, els). Without one the classic dial shows. */

#include <stdint.h>

#include "services/watch_face_spec.h"

/* Loads the saved face. Main task, after nvs_flash_init. */
void chronvs_watch_face_init(void);
/* The face to draw, or NULL for the classic dial. Main task. */
const chronvs_face_t *chronvs_watch_face_get(void);
/* Bumped by every applied face, so the dial knows when to redraw. */
uint32_t chronvs_watch_face_revision(void);
/* Queues a face from the phone; an empty spec returns to the classic dial.
 * Any task (the Bluetooth one). */
void chronvs_watch_face_receive(const char *name, uint32_t background, const char *spec);
/* Saves and applies a queued face. Main task. */
void chronvs_watch_face_poll(void);
