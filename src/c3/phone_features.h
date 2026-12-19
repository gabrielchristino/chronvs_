#pragma once

#include "services/Relogio_service.h"
#include "services/phone_calendar.h"
#include "services/weather_service.h"

typedef enum {
    CHRONVS_PHONE_FEATURE_NONE, CHRONVS_PHONE_FEATURE_ALARMS, CHRONVS_PHONE_FEATURE_WEATHER,
    CHRONVS_PHONE_FEATURE_TRACK, CHRONVS_PHONE_FEATURE_PLAYING, CHRONVS_PHONE_FEATURE_FIND,
    CHRONVS_PHONE_FEATURE_CALENDAR, CHRONVS_PHONE_FEATURE_CALENDAR_REMOVE, CHRONVS_PHONE_FEATURE_CALL,
    CHRONVS_PHONE_FEATURE_CALENDAR_SYNC,
} chronvs_phone_feature_kind_t;

typedef struct { char track[81], artist[49]; } chronvs_phone_track_t;
typedef enum {
    CHRONVS_CALL_NONE, CHRONVS_CALL_INCOMING, CHRONVS_CALL_OUTGOING, CHRONVS_CALL_ACTIVE,
    CHRONVS_CALL_ENDED,
} chronvs_call_state_t;
typedef struct { uint8_t state; char name[49], number[25]; } chronvs_phone_call_t;
typedef struct {
    chronvs_phone_feature_kind_t kind;
    union {
        chronvs_phone_alarm_t alarms[CHRONVS_PHONE_ALARM_LIMIT];
        chronvs_weather_snapshot_t weather;
        chronvs_phone_track_t music;
        chronvs_phone_event_t event;
        chronvs_phone_call_t call;
        int32_t id;
        bool active;
    } data;
} chronvs_phone_feature_t;

bool chronvs_phone_feature_parse(const char *line, chronvs_phone_feature_t *result);
void chronvs_phone_features_receive(const chronvs_phone_feature_t *packet);
void chronvs_phone_features_poll(void);
bool chronvs_phone_find_requested(void);
void chronvs_phone_music_status(chronvs_phone_track_t *track, bool *playing);
/* Main task: current call, or CHRONVS_CALL_NONE. */
void chronvs_phone_call_status(chronvs_phone_call_t *call);
void chronvs_phone_call_clear(void);
/* Any task: true once after Gadgetbridge sent force_calendar_sync_start. */
bool chronvs_phone_calendar_sync_requested(void);
/* {"t":"force_calendar_sync","ids":[...]} + CRLF with the ids the watch holds:
 * Gadgetbridge then forgets the events it marked as sent but the watch lacks,
 * and sends them again. Returns the length, or 0 if it does not fit. */
size_t chronvs_phone_calendar_sync_text(char *out, size_t capacity, const int32_t *ids, unsigned count);
