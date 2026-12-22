#pragma once

/* Firmware update over Bluetooth (docs/ota.md). The phone streams the image
 * in chronvs-ota lines; the NimBLE task writes it with esp_ota into the
 * other app slot, and the Bluetooth session task sends the replies. After
 * the restart the bootloader keeps the new image on probation: it is
 * confirmed when the Gadgetbridge Chronvs fork says hello again, and rolled
 * back if that does not happen within ROLLBACK_AFTER, or if it crashes
 * before. Protocol: c3/phone_ota_protocol.h. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "c3/phone_ota_protocol.h"

/* Main task, at boot: logs the running build and notes a pending image. */
void chronvs_phone_ota_boot_check(void);
/* Main loop: restart after a verified update, roll back an unconfirmed image. */
void chronvs_phone_ota_poll(void);

/* NimBLE task. */
void chronvs_phone_ota_receive(chronvs_ota_line_kind_t kind, const chronvs_ota_line_t *line);
/* The fork said hello: the running image works with Bluetooth. */
void chronvs_phone_ota_confirm(void);
/* The link dropped: an unfinished update is discarded. */
void chronvs_phone_ota_link_lost(void);

/* An update is being received (keeps the Bluetooth link open). */
bool chronvs_phone_ota_active(void);

/* Any task: state for the progress screen. FAILED lasts a few seconds. */
typedef enum {
    CHRONVS_OTA_STAGE_IDLE,
    CHRONVS_OTA_STAGE_RECEIVING,
    CHRONVS_OTA_STAGE_RESTARTING,
    CHRONVS_OTA_STAGE_FAILED,
} chronvs_phone_ota_stage_t;
typedef struct {
    chronvs_phone_ota_stage_t stage;
    uint32_t done, total; /* Bytes written and announced. */
} chronvs_phone_ota_progress_t;
void chronvs_phone_ota_progress(chronvs_phone_ota_progress_t *out);

/* Bluetooth session task: sends the pending reply, if any. */
typedef bool (*chronvs_phone_ota_write_t)(uint16_t connection, const char *line);
void chronvs_phone_ota_send(uint16_t connection, chronvs_phone_ota_write_t write);
/* Running firmware, for Ajustes: version (git describe of the build, the tag
 * in a release), build date and time, and app slot. Static strings. */
typedef struct {
    const char *version, *date, *time, *partition;
} chronvs_phone_ota_about_t;
void chronvs_phone_ota_about(chronvs_phone_ota_about_t *out);
/* {"t":"chronvs-ver",...} line with the version (git describe), the build
 * date and the running slot. */
size_t chronvs_phone_ota_version_text(char *out, size_t capacity);
