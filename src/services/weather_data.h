#pragma once

/* Pure helpers for the weather snapshot: validation, WMO weather codes and
 * the "updated ... ago" text. No I/O; tested on the PC. */

#include "services/weather_service.h"
#include "services/rtc_service.h"

typedef enum { WEATHER_SUN, WEATHER_PARTLY_CLOUDY, WEATHER_CLOUD,
               WEATHER_FOG, WEATHER_RAIN, WEATHER_SNOW, WEATHER_STORM }
               chronvs_weather_icon_t;

/* Temperatures -90..70 C, min <= max, humidity <= 100 %, a known WMO code
 * and a timestamp in 2000..2099. */
bool chronvs_weather_snapshot_valid(const chronvs_weather_snapshot_t *snapshot);
/* Local wall-clock time as seconds since 1970 (no timezone), or -1 when
 * invalid. Used to stamp and age snapshots in the watch's own time. */
int64_t chronvs_weather_local_epoch(const chronvs_time_t *time);
/* Portuguese description of a WMO code, or NULL for an unknown code. */
const char *chronvs_weather_condition(int code);
/* Icon for a WMO code; unknown codes fall back to rain. */
chronvs_weather_icon_t chronvs_weather_icon(int code);
/* "Atualizado há 3 h" style text from the snapshot's local epoch to now
 * (same clock as chronvs_weather_local_epoch()). */
void chronvs_weather_age(const chronvs_weather_snapshot_t *snapshot,
                         int64_t now, char *text, size_t size);
