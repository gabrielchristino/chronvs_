#pragma once

#include "services/Relogio_service.h"
#include "services/phone_calendar.h"
#include "services/weather_service.h"

/* Gadgetbridge packets other than notifications: alarms, weather, music,
 * "find watch", calls and calendar. The BLE task parses and hands them over;
 * the main task applies them in chronvs_phone_features_poll(). */

typedef enum {
    CHRONVS_PHONE_FEATURE_NONE, CHRONVS_PHONE_FEATURE_ALARMS, CHRONVS_PHONE_FEATURE_WEATHER,
    CHRONVS_PHONE_FEATURE_TRACK, CHRONVS_PHONE_FEATURE_PLAYING, CHRONVS_PHONE_FEATURE_FIND,
    CHRONVS_PHONE_FEATURE_CALENDAR, CHRONVS_PHONE_FEATURE_CALENDAR_REMOVE, CHRONVS_PHONE_FEATURE_CALL,
    CHRONVS_PHONE_FEATURE_CALENDAR_SYNC, CHRONVS_PHONE_FEATURE_STATUS, CHRONVS_PHONE_FEATURE_CAMERA,
    CHRONVS_PHONE_FEATURE_NAV,
} chronvs_phone_feature_kind_t;

/* GB({"t":"chronvs-nav",...}): turn-by-turn from the phone's navigation app
 * (Gadgetbridge NavigationInfoSpec). action follows its ACTION_ numbers:
 * 1 continue, 2-4 left (slight 3, sharp 4), 5-7 right (slight 6, sharp 7),
 * 8-9 keep left/right, 10-11 U-turn, 12 off route, 13-16 roundabout, 17 finish,
 * 18 merge. */
enum { CHRONVS_NAV_FINISH = 17, CHRONVS_NAV_LAST = 18 };
typedef struct {
    char instruction[96], distance[16], eta[8];
    uint8_t action;
} chronvs_phone_nav_t;

/* GB({"t":"chronvs-cam","s":...}): the phone's camera screen reports back. */
typedef enum {
    CHRONVS_CAMERA_UNKNOWN, CHRONVS_CAMERA_OPEN, CHRONVS_CAMERA_SHOT, CHRONVS_CAMERA_CLOSED,
    CHRONVS_CAMERA_ERROR,
} chronvs_camera_state_t;

/* GB({"t":"chronvs-phone",...}) from the Gadgetbridge Chronvs fork after the
 * hello and whenever it changes: battery, ringer and next Android alarm. */
typedef enum { CHRONVS_RINGER_NORMAL, CHRONVS_RINGER_VIBRATE, CHRONVS_RINGER_SILENT } chronvs_ringer_t;
typedef struct {
    int8_t battery;       /* 0..100, -1 unknown. */
    bool charging;
    uint8_t ringer;       /* chronvs_ringer_t */
    int32_t alarm_minute; /* Next alarm, local minutes since 2000-01-01; 0 none. */
} chronvs_phone_status_t;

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
        chronvs_phone_status_t status;
        chronvs_phone_nav_t nav;
        int32_t id;
        bool active;
    } data;
} chronvs_phone_feature_t;

/* Parses one GB({...}) line; false if it is not a supported feature or a
 * field is invalid. Pure, any task. */
bool chronvs_phone_feature_parse(const char *line, chronvs_phone_feature_t *result);
/* BLE task: calendar changes go straight to the calendar bank (it has its
 * own lock); the rest wait in a locked inbox, newest of each kind wins. */
void chronvs_phone_features_receive(const chronvs_phone_feature_t *packet);
/* Main task: saves phone alarms, applies weather (stamped with the watch's
 * local time), and updates music, call and "find watch" state. */
void chronvs_phone_features_poll(void);
/* Gadgetbridge asked the watch to signal itself; lasts 30 s or until it
 * sends the stop. */
bool chronvs_phone_find_requested(void);
/* A tap on the find screen ends the request before its 30 s. */
void chronvs_phone_find_stop(void);
/* Main task: last track and play state reported by the phone. */
void chronvs_phone_music_status(chronvs_phone_track_t *track, bool *playing);
/* Main task: last phone status; false before the fork sent one. */
bool chronvs_phone_status_get(chronvs_phone_status_t *out);
/* Main task: shows a ringer change asked by the watch before the phone confirms it. */
void chronvs_phone_status_set_ringer(chronvs_ringer_t ringer);
/* Main task: last navigation step; false without one in the last 10 min.
 * serial changes with every step. */
bool chronvs_phone_nav_get(chronvs_phone_nav_t *out, uint32_t *serial);
/* Main task: last camera report and how many photos were taken since
 * chronvs_phone_camera_reset(). */
chronvs_camera_state_t chronvs_phone_camera_state(unsigned *shots);
void chronvs_phone_camera_reset(void);
/* Main task: current call, or CHRONVS_CALL_NONE. */
void chronvs_phone_call_status(chronvs_phone_call_t *call);
/* Main task: closes the call screen state (e.g. after the link is lost). */
void chronvs_phone_call_clear(void);
/* Any task: true once after Gadgetbridge sent force_calendar_sync_start. */
bool chronvs_phone_calendar_sync_requested(void);
/* {"t":"force_calendar_sync","ids":[...]} + CRLF with the ids the watch holds:
 * Gadgetbridge then forgets the events it marked as sent but the watch lacks,
 * and sends them again. Returns the length, or 0 if it does not fit. */
size_t chronvs_phone_calendar_sync_text(char *out, size_t capacity, const int32_t *ids, unsigned count);
