#include "c3/time.h"

#include <stdlib.h>
#include <sys/time.h>
#include <time.h>

#include "apps/watch_app.h"
#include "core/calendar.h"
#include "services/Relogio_service.h"

static void observe_system_time(void) {
    const time_t now = time(NULL);
    struct tm local;
    if (!localtime_r(&now, &local) || local.tm_year < 100 || local.tm_year >= 200) return;
    const chronvs_time_t sample = {
        .year = local.tm_year - 100, .month = local.tm_mon + 1, .day = local.tm_mday,
        .hour = local.tm_hour, .minute = local.tm_min, .second = local.tm_sec,
        .weekday = local.tm_wday, .valid = true,
    };
    chronvs_Relogio_observe_time(&sample);
    chronvs_watch_app_refresh();
}

bool chronvs_c3_time_set_epoch(int64_t seconds) {
    const struct timeval value = {.tv_sec = seconds};
    if (settimeofday(&value, NULL) != 0) return false;
    observe_system_time();
    return true;
}

bool chronvs_c3_time_set(const chronvs_time_t *sample) {
    if (!chronvs_calendar_valid(2000 + sample->year, sample->month, sample->day) ||
        sample->hour > 23 || sample->minute > 59) return false;
    struct tm local = {
        .tm_year = sample->year + 100, .tm_mon = sample->month - 1, .tm_mday = sample->day,
        .tm_hour = sample->hour, .tm_min = sample->minute, .tm_isdst = -1,
    };
    time_t seconds = mktime(&local);
    return seconds != (time_t)-1 && chronvs_c3_time_set_epoch(seconds);
}

void chronvs_c3_time_init(void) {
    setenv("TZ", "BRT3", 1);
    tzset();
    observe_system_time();
}

bool chronvs_c3_time_valid(void) { return time(NULL) >= 1735689600; /* 2025-01-01 */ }
