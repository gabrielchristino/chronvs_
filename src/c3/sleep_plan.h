#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Pure rules of the sleep schedule (tested on the PC). Minutes of the day
 * 0..1439; a window may cross midnight (23:00 -> 07:00). start == end is no
 * window. */
typedef struct {
    bool enabled;
    uint16_t start, end;
} chronvs_sleep_plan_t;

bool chronvs_sleep_plan_valid(const chronvs_sleep_plan_t *plan);
bool chronvs_sleep_in_window(const chronvs_sleep_plan_t *plan, unsigned minute);
/* Seconds from minute:second until the window ends (0 outside it). */
uint32_t chronvs_sleep_seconds_to_end(const chronvs_sleep_plan_t *plan, unsigned minute, unsigned second);
/* How long to sleep: until the end of the window or, when an alarm or
 * reminder comes first (next_event seconds away, negative for none),
 * CHRONVS_SLEEP_EARLY_S before it, never past CHRONVS_SLEEP_NIGHT_MAX_S.
 * 0 means stay awake: too close to sleep. */
#define CHRONVS_SLEEP_EARLY_S 90
#define CHRONVS_SLEEP_MIN_S 180
/* A night sleep lasts at most an hour: each timer wake and its Bluetooth
 * window draw enough current to keep the IP5306 from cutting the power,
 * which a whole night in deep sleep did (23/12/2026; 1 h 02 min survived). */
#define CHRONVS_SLEEP_NIGHT_MAX_S 3600
uint32_t chronvs_sleep_duration(uint32_t to_end, int64_t next_event);
/* PERIODIC link mode: sleep until the next Bluetooth window, or CHRONVS_SLEEP_EARLY_S before
 * the next event when it comes first. 0 below CHRONVS_LINK_MIN_S: not worth a
 * boot, stay awake with the display off. */
#define CHRONVS_LINK_PERIOD_S 120
#define CHRONVS_LINK_MIN_S 30
/* PERIODIC away from the phone: after CHRONVS_LINK_AWAY_MISSES windows in a
 * row without it, the period grows until it answers or the user touches the
 * display. A window with the display off gives up after CHRONVS_LINK_SEEK_MS
 * without a connection: Android scans about every 5 s (24/12/2026: six of
 * seven connections took 0.6-1.3 s, the other, behind walls, 4.5 s). */
#define CHRONVS_LINK_AWAY_MISSES 3
#define CHRONVS_LINK_AWAY_PERIOD_S 300
#define CHRONVS_LINK_SEEK_MS 6000
uint32_t chronvs_sleep_link_period(unsigned misses);
uint32_t chronvs_sleep_periodic_duration(int64_t to_window, int64_t next_event);
/* How the watch keeps in touch with the phone (Ajustes > Conexao).
 * ALWAYS: held link, light sleep. PERIODIC: with the display off, deep sleep
 * between windows CHRONVS_LINK_PERIOD_S apart. SCREEN: connects only while the
 * display is on, then deep-sleeps until a touch, or an alarm. The
 * sleep schedule still applies on top. */
typedef enum {
    CHRONVS_LINK_ALWAYS, CHRONVS_LINK_PERIODIC, CHRONVS_LINK_SCREEN, CHRONVS_LINK_COUNT,
} chronvs_link_mode_t;
/* ALWAYS without the phone: after CHRONVS_LINK_AWAY_S it behaves as PERIODIC,
 * and after CHRONVS_LINK_HIBERNATE_S it looks for the phone only once per
 * CHRONVS_LINK_HIBERNATE_PERIOD_S (an hour at most, for the IP5306, as at
 * night) and whenever the display lights. Finding it restores ALWAYS at once.
 * away_s: seconds since the first window that missed the phone, 0 if none. */
#define CHRONVS_LINK_AWAY_S 600
#define CHRONVS_LINK_HIBERNATE_S 3600
#define CHRONVS_LINK_HIBERNATE_PERIOD_S 3600
chronvs_link_mode_t chronvs_sleep_link_effective(chronvs_link_mode_t chosen, int64_t away_s);
bool chronvs_sleep_link_hibernates(chronvs_link_mode_t chosen, int64_t away_s);
/* SCREEN: seconds to sleep, 0 for no timer (only a touch wakes), -1 to stay
 * awake because the event is near. The slow clock drifts and nothing corrects
 * it during a long sleep, so the watch wakes 2% of the wait early (at least
 * CHRONVS_SLEEP_EARLY_S), syncs the time and sleeps the rest. */
#define CHRONVS_LINK_MAX_SLEEP_S (30 * 86400)
int32_t chronvs_sleep_screen_duration(int64_t next_event);
/* Seconds until the first Bluetooth window after a deep-sleep wake, from
 * the schedule kept in RTC memory: right away after the timer (the nap waited
 * for it); soon after a glance (a touch in PERIODIC or SCREEN) when the last window is older than
 * CHRONVS_LINK_FRESH_S, so a glance brings what the phone holds; otherwise the
 * time left, so touches never postpone a window. */
#define CHRONVS_LINK_FRESH_S 60
uint32_t chronvs_sleep_window_delay(int64_t since_last, int64_t to_next, bool timer_wake, bool glance);
/* 32-bit NVS form: bit 22 enabled, bits 11..21 start, bits 0..10 end. */
uint32_t chronvs_sleep_plan_pack(const chronvs_sleep_plan_t *plan);
bool chronvs_sleep_plan_unpack(uint32_t value, chronvs_sleep_plan_t *plan);
