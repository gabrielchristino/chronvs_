#pragma once

#include <stdbool.h>
#include <stdint.h>

/* What the watch sends to the phone on its own: queued commands (music,
 * find phone, calls) and the single reply or SMS slot. The public calls that
 * fill them (chronvs_c3_phone_send, _reply, _sms) stay in c3/phone_time.h;
 * this header is for the Bluetooth session in c3/phone_time.c. */

typedef bool (*chronvs_phone_outbox_write_t)(uint16_t connection, const char *line);

/* Session worker: writes the oldest command, then the reply or SMS, dropping
 * what has expired. False when the link refused a line: try again later. */
bool chronvs_phone_outbox_send(uint16_t connection, chronvs_phone_outbox_write_t write);
/* Something is waiting to be sent. */
bool chronvs_phone_outbox_waiting(void);
/* Main task, with no session running: drops what has expired and says
 * whether anything is left. During a session only the worker removes items. */
bool chronvs_phone_outbox_discard_expired(int64_t now);
/* Drops everything; a waiting reply or SMS is marked as expired. */
void chronvs_phone_outbox_clear(void);
