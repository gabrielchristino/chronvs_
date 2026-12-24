#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "services/rtc_service.h"

/* Calendar events received from Gadgetbridge (compact C3 profile only).
 * They are kept apart from local reminders, are read-only on the watch and
 * persist in NVS. The bank keeps the earliest upcoming events when full. */
#define CHRONVS_PHONE_EVENT_LIMIT 10
#define CHRONVS_PHONE_EVENT_TITLE_BYTES 64
#define CHRONVS_PHONE_EVENT_PLACE_BYTES 40

typedef struct {
    int32_t id;
    uint32_t start;    /* UTC seconds since 1970. */
    uint32_t duration; /* Seconds. */
    uint8_t all_day;
    uint8_t alerted;
    char title[CHRONVS_PHONE_EVENT_TITLE_BYTES];
    char location[CHRONVS_PHONE_EVENT_PLACE_BYTES];
} chronvs_phone_event_t;

/* Main task. Loads the bank from NVS. */
void chronvs_phone_calendar_init(void);
/* Any task: the BLE host applies changes under a lock without blocking on NVS. */
void chronvs_phone_calendar_put(const chronvs_phone_event_t *event);
void chronvs_phone_calendar_remove(int32_t id);
/* Main task: persists pending changes and raises alerts at the start time. */
void chronvs_phone_calendar_poll(void);
uint32_t chronvs_phone_calendar_revision(void);
/* Copies the event at index, ordered by start time. */
bool chronvs_phone_calendar_get(unsigned index, chronvs_phone_event_t *event);
/* Seconds until the next start alert, -1 when none. */
int64_t chronvs_phone_calendar_next_alert(void);
/* Returns true and the event whose start alert is pending. */
bool chronvs_phone_calendar_alert(chronvs_phone_event_t *event);
void chronvs_phone_calendar_dismiss(int32_t id);
/* Civil date/time of a UTC instant (local zone; all-day events use their UTC date). */
bool chronvs_phone_calendar_local(uint32_t utc, bool all_day, chronvs_time_t *out);
