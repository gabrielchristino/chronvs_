#pragma once

/* Contacts, settings and notes kept in step with the Gadgetbridge Chronvs
 * fork (protocol in c3/phone_sync_protocol.h). */

#include <stdbool.h>
#include <stdint.h>

/* Bluetooth task: takes a sync line; false if the line is not one. */
bool chronvs_phone_sync_receive(const char *line);
/* Bluetooth task: the fork said hello; the watch sends what it holds. */
void chronvs_phone_sync_connected(void);
/* Bluetooth task: writes what is ready. False when the link refused a line. */
typedef bool (*chronvs_phone_sync_write_t)(uint16_t connection, const char *line);
bool chronvs_phone_sync_send(uint16_t connection, chronvs_phone_sync_write_t write);
/* Main (UI) task: applies what arrived and prepares the answers. */
void chronvs_phone_sync_poll(void);
