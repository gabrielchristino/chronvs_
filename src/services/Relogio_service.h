#pragma once

/* Timer, stopwatch, weekly alarms and dated reminders, with one alert queue.
 * All calls belong to the main/LVGL task. Deadlines use esp_timer (monotonic
 * microseconds); the civil schedule extrapolates the last valid wall-clock
 * reading from chronvs_Relogio_observe_time() with the same counter.
 * Storage: NVS namespace "aion" (kept for existing data), keys alarms_v1,
 * phone_alarms_v1 and reminders_v1. */

#include "services/rtc_service.h"

#define CHRONVS_LOCAL_ALARM_LIMIT 12
#define CHRONVS_PHONE_ALARM_LIMIT 16
/* Alarm indexes: 0..11 local, 12..27 from the phone (in packet order). */
#define CHRONVS_ALARM_LIMIT (CHRONVS_LOCAL_ALARM_LIMIT + CHRONVS_PHONE_ALARM_LIMIT)

/* One Gadgetbridge alarm. days: bit 0 = Sunday ... bit 6 = Saturday; 0 means
 * a one-shot alarm, which rings on the next matching minute and is then
 * marked as consumed until the phone changes that entry. */
typedef struct { uint8_t hour, minute, days, enabled; } chronvs_phone_alarm_t;
/* Replaces the phone alarm bank with a full packet. Saves to NVS before
 * applying; false if an entry is invalid or the write fails (bank kept). */
bool chronvs_alarm_import_phone(const chronvs_phone_alarm_t alarms[CHRONVS_PHONE_ALARM_LIMIT]);
/* True for a phone alarm index (12..27) whose entry is a one-shot. */
bool chronvs_alarm_phone_once(unsigned index);
/* Increments when the phone bank changes or a one-shot is consumed or
 * dismissed, so screens know when to rebuild their list. */
uint32_t chronvs_alarm_phone_revision(void);

/* days: bit 0 = Sunday ... bit 6 = Saturday; 0 = free slot. */
typedef struct { uint8_t hour, minute, days; } chronvs_alarm_t;

/* Loads alarms and reminders from NVS. Call once after nvs_flash_init(). */
void chronvs_Relogio_init(void);
/* Feeds a valid wall-clock reading (phone or manual setting). Invalid
 * or impossible dates are ignored. Repeated reads of the same second keep
 * the subsecond anchor. */
void chronvs_Relogio_observe_time(const chronvs_time_t *time);
/* Call every main-loop pass: expires the timer and snoozes and, once per
 * second, matches alarms and reminders against the extrapolated clock. */
void chronvs_Relogio_poll(void);

/* Countdown of 1..120 minutes; other values are ignored. Restarting
 * replaces the running countdown and clears its pending alert. */
void chronvs_timer_start(uint32_t minutes);
void chronvs_timer_cancel(void);
/* Whole seconds left, rounded up; 0 when idle or expired. */
uint32_t chronvs_timer_remaining(void);
bool chronvs_timer_running(void);

/* Stopwatch advances during light sleep and while its app is hidden. */
void chronvs_stopwatch_start(void);
void chronvs_stopwatch_pause(void);
/* Back to zero; keeps running if it was running. */
void chronvs_stopwatch_reset(void);
bool chronvs_stopwatch_running(void);
uint64_t chronvs_stopwatch_elapsed_ms(void);

/* Alarm at index 0..CHRONVS_ALARM_LIMIT-1, or NULL for a free slot, a
 * disabled phone alarm or a consumed one-shot that is not ringing or
 * snoozed. Valid until the next change. */
const chronvs_alarm_t *chronvs_alarm_get(unsigned index);
/* Creates a local alarm (hour 0..23, minute 0..59, days 1..127) and saves
 * it. False when the 12 local slots are full or the NVS write fails. */
bool chronvs_alarm_create(uint8_t hour, uint8_t minute, uint8_t days);
/* Deletes a local alarm; phone alarms are only changed by the phone. */
bool chronvs_alarm_delete(unsigned index);

/* Oldest pending alert: -2 = none, -1 = timer, 0..CHRONVS_ALARM_LIMIT-1 =
 * alarm, CHRONVS_ALARM_LIMIT + n = reminder n. The timer comes first, then
 * alarms, then reminders. Pending alerts stay queued until dismissed. */
int chronvs_Relogio_alert(void);
/* Dismisses the current alert. extra_minutes > 0 restarts the timer or
 * snoozes the alarm for that long; a reminder is marked as done. */
void chronvs_Relogio_dismiss(uint32_t extra_minutes);

#define CHRONVS_REMINDER_LIMIT 12
#define CHRONVS_REMINDER_CHARS 40
#define CHRONVS_REMINDER_BYTES (CHRONVS_REMINDER_CHARS * 2 + 1)
/* year is 0..99 (2000..2099). title: UTF-8, one line, up to 40 characters. */
typedef struct {
    uint8_t year, month, day, hour, minute, done;
    char title[CHRONVS_REMINDER_BYTES];
} chronvs_reminder_t;
/* Dated, one-shot reminders share the clock and alert queue. IDs in the alert
 * queue start at CHRONVS_ALARM_LIMIT. Overdue reminders alert after reboot too. */
const chronvs_reminder_t *chronvs_reminder_get(unsigned index);
/* Saves a new reminder in the future. False if invalid, in the past, the
 * clock is unknown, the 12 slots are full or the NVS write fails. */
bool chronvs_reminder_create(const chronvs_reminder_t *reminder);
bool chronvs_reminder_delete(unsigned index);
/* Marks a reminder as done (kept in the list, no further alert). */
bool chronvs_reminder_complete(unsigned index);
/* Current local time extrapolated from the last observed reading. False
 * until a valid time was observed or outside 2000..2099. */
bool chronvs_Relogio_time(chronvs_time_t *time);
/* Seconds until the next armed alarm or pending reminder, or -1 (sleep
 * schedule). */
int64_t chronvs_Relogio_next_event(void);
/* True while something lives only in RAM and deep sleep would lose it: a
 * running timer, stopwatch or snooze, or an alert waiting to show. */
bool chronvs_Relogio_busy(void);
/* Increments on every reminder change. */
uint32_t chronvs_reminder_revision(void);
