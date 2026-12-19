#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    CHRONVS_PHONE_IDLE,
    CHRONVS_PHONE_WAITING,
    CHRONVS_PHONE_SEARCHING,
    CHRONVS_PHONE_CONNECTED,
    CHRONVS_PHONE_SYNCED,
    CHRONVS_PHONE_EXPIRED,
    CHRONVS_PHONE_ERROR,
} chronvs_phone_time_status_t;

typedef enum {
    CHRONVS_PHONE_PLAY_PAUSE, CHRONVS_PHONE_PREVIOUS, CHRONVS_PHONE_NEXT,
    CHRONVS_PHONE_RING, CHRONVS_PHONE_STOP_RING,
    CHRONVS_PHONE_VOLUME_DOWN, CHRONVS_PHONE_VOLUME_UP,
    CHRONVS_PHONE_CALL_ACCEPT, CHRONVS_PHONE_CALL_REJECT, CHRONVS_PHONE_CALL_END,
    CHRONVS_PHONE_COMMAND_COUNT,
} chronvs_phone_command_t;

void chronvs_c3_phone_time_start(void);
void chronvs_c3_phone_controls_set_visible(bool visible);
bool chronvs_c3_phone_send(chronvs_phone_command_t action);
/* Any task: number of queued commands written to the phone since boot. */
uint32_t chronvs_c3_phone_commands_sent(void);
/* Queues one notification reply (UTF-8). False if another is still waiting
 * or the text does not fit. It expires after 60 s without a connection. */
bool chronvs_c3_phone_reply(int32_t id, const char *text);
/* Main task: queues a new SMS; shares the reply slot and its state. */
bool chronvs_c3_phone_sms(const char *phone, const char *text);
typedef enum { CHRONVS_REPLY_IDLE, CHRONVS_REPLY_WAITING, CHRONVS_REPLY_SENT, CHRONVS_REPLY_EXPIRED } chronvs_reply_state_t;
chronvs_reply_state_t chronvs_c3_phone_reply_state(void);
bool chronvs_c3_phone_connected(void);
void chronvs_c3_phone_time_cancel(void);
void chronvs_c3_phone_sync_stop(void);
void chronvs_c3_phone_time_poll(void);
bool chronvs_c3_phone_time_active(void);
chronvs_phone_time_status_t chronvs_c3_phone_time_status(void);
