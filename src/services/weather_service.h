#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Last weather reading from Gadgetbridge, validated, cached under a lock and
 * saved in NVS (weather/snapshot_v1); see docs/weather.md. The watch does
 * not fetch weather itself. */

/* FETCHING and ERROR are no longer set: they belonged to the old Wi-Fi
 * download. A reading from the phone moves the state to SUCCESS. */
typedef enum { CHRONVS_WEATHER_IDLE, CHRONVS_WEATHER_FETCHING,
               CHRONVS_WEATHER_SUCCESS, CHRONVS_WEATHER_ERROR }
               chronvs_weather_state_t;
typedef struct {
    float temperature_c, apparent_temperature_c, minimum_c, maximum_c;
    uint8_t humidity_percent;
    int16_t weather_code;
    /* Local civil seconds since 1970-01-01, intentionally not UTC. */
    int64_t updated_epoch;
    bool valid;
    bool from_phone;
    char location[49];
} chronvs_weather_snapshot_t;

/* Call from the LVGL task; creates the lock and loads NVS once, without Wi-Fi. */
bool chronvs_weather_init(void);
/* Copies the cached reading; false when there is none. Any task. */
bool chronvs_weather_get_snapshot(chronvs_weather_snapshot_t *snapshot);
chronvs_weather_state_t chronvs_weather_state(void);
/* True once per new reading (the Clima app redraws on it); copies it and an
 * empty error text. snapshot and error may be NULL. */
bool chronvs_weather_take_result(chronvs_weather_snapshot_t *snapshot,
                                 char *error, size_t error_size);
/* Main task: validates, caches and saves a reading stamped with local time
 * (chronvs_weather_local_epoch()). False if it is invalid. */
bool chronvs_weather_accept_phone(const chronvs_weather_snapshot_t *snapshot);
