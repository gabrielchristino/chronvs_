#pragma once

/* Copy of the serial log kept in RAM for the Gadgetbridge Chronvs fork.
 * chronvs_phone_log_init() wraps the ESP-IDF log output: every line still
 * goes to the serial, and info, warning and error lines are also kept in a
 * small ring (oldest lines are overwritten). The Bluetooth task delivers
 * them with chronvs_phone_log_send() while a phone that asked for them is
 * connected. The serial never carries notification text or contacts, so
 * the copy does not either. Protocol: c3/phone_log_protocol.h. */

#include <stdbool.h>
#include <stdint.h>

/* Call once, early in app_main. */
void chronvs_phone_log_init(void);

/* Line writer of the Bluetooth task (the same as phone_outbox). */
typedef bool (*chronvs_phone_log_write_t)(uint16_t connection, const char *line);

/* Sends at most one chronvs-log line with the oldest undelivered lines.
 * Returns true when something was sent and more may be waiting. */
bool chronvs_phone_log_send(uint16_t connection, chronvs_phone_log_write_t write);

/* True when there are lines not yet delivered. */
bool chronvs_phone_log_pending(void);
