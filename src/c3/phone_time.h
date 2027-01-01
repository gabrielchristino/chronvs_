#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "c3/sleep_plan.h"

/* Bluetooth LE link to Gadgetbridge (Bangle.js protocol over Nordic UART).
 * A task opens a 15 s window every 3 min, and longer ones while a phone
 * screen, a call or a queued message needs the link; see
 * docs/esp32-2424s012c.md. Calls are from the main task unless noted. */

/* State of a manual time sync started in Ajustes ("Hora pelo celular"). */
typedef enum {
    CHRONVS_PHONE_IDLE,
    CHRONVS_PHONE_WAITING,
    CHRONVS_PHONE_SEARCHING,
    CHRONVS_PHONE_CONNECTED,
    CHRONVS_PHONE_SYNCED,
    CHRONVS_PHONE_EXPIRED,   /* The window ended without a time. */
    CHRONVS_PHONE_ERROR,     /* Advertising failed or the time was rejected. */
} chronvs_phone_time_status_t;

/* Commands written to the phone as Bangle.js events (music, find phone,
 * calls). Order matches chronvs_phone_command_text(). */
typedef enum {
    CHRONVS_PHONE_PLAY_PAUSE, CHRONVS_PHONE_PREVIOUS, CHRONVS_PHONE_NEXT,
    CHRONVS_PHONE_RING, CHRONVS_PHONE_STOP_RING,
    CHRONVS_PHONE_VOLUME_DOWN, CHRONVS_PHONE_VOLUME_UP,
    CHRONVS_PHONE_CALL_ACCEPT, CHRONVS_PHONE_CALL_REJECT, CHRONVS_PHONE_CALL_END,
    /* Gadgetbridge Chronvs fork only (chronvs-cmd). */
    CHRONVS_PHONE_RINGER_NORMAL, CHRONVS_PHONE_RINGER_VIBRATE, CHRONVS_PHONE_RINGER_SILENT,
    CHRONVS_PHONE_CAMERA_OPEN, CHRONVS_PHONE_CAMERA_SHOOT, CHRONVS_PHONE_CAMERA_CLOSE,
    CHRONVS_PHONE_COMMAND_COUNT,
} chronvs_phone_command_t;

/* Asks for a manual window that waits for the phone's time (Ajustes). */
void chronvs_c3_phone_time_start(void);
/* Music and Localizar celular: keep the link while their screen is open. */
void chronvs_c3_phone_controls_set_visible(bool visible);
/* Queues a command for the next connection (six slots, 30 s each). False if
 * the queue is full or the command is out of range. Any task. */
bool chronvs_c3_phone_send(chronvs_phone_command_t action);
/* Any task: number of queued commands written to the phone since boot. */
uint32_t chronvs_c3_phone_commands_sent(void);
/* Queues one notification reply (UTF-8). False if another is still waiting
 * or the text does not fit. It expires after 60 s without a connection. */
bool chronvs_c3_phone_reply(int32_t id, const char *text);
/* Main task: queues a new SMS; shares the reply slot and its state. */
bool chronvs_c3_phone_sms(const char *phone, const char *text);
typedef enum { CHRONVS_REPLY_IDLE, CHRONVS_REPLY_WAITING, CHRONVS_REPLY_SENT, CHRONVS_REPLY_EXPIRED } chronvs_reply_state_t;
/* State of the reply/SMS slot, for the screen that queued it. */
chronvs_reply_state_t chronvs_c3_phone_reply_state(void);
/* Gadgetbridge is connected and subscribed to the UART right now. */
bool chronvs_c3_phone_connected(void);
/* Leaves the manual time window started by chronvs_c3_phone_time_start(). */
void chronvs_c3_phone_time_cancel(void);
/* Desligar: ends the open window and drops queued commands and replies, so
 * the watch can enter deep sleep (power_menu.c). */
void chronvs_c3_phone_sync_stop(void);
/* Main loop: applies the phone's time, delivers received features (alarms,
 * weather, music, calls, calendar) and schedules the next window. */
void chronvs_c3_phone_time_poll(void);
/* A window is requested or open, or a message waits for one. While true,
 * the watch does not enter deep sleep. */
bool chronvs_c3_phone_time_active(void);
/* Seconds until the next periodic Bluetooth window (PERIODIC sleeps until it). */
int32_t chronvs_c3_phone_time_seconds_to_window(void);
/* Keep link mode (CHRONVS_PHONE_LINK_MODE 2): false makes a held link end
 * like a normal window (the other link modes, the sleep schedule). Main task. */
void chronvs_c3_phone_link_allow_hold(bool allow);
/* The link mode in force: the chosen one, stepped down while ALWAYS cannot
 * find the phone (c3/sleep_plan.h). */
chronvs_link_mode_t chronvs_c3_phone_link_mode(void);
/* Manual sync state; IDLE outside a manual window. */
chronvs_phone_time_status_t chronvs_c3_phone_time_status(void);
