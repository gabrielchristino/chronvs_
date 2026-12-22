#pragma once

#include "services/rtc_service.h"

/* System clock of the C3 (no RTC chip): local time is BRT (UTC-3), set by
 * Gadgetbridge on every Bluetooth connection or by hand. It survives deep
 * sleep but not a power loss. Every change is passed to
 * chronvs_Relogio_observe_time(). Main task. */

/* Sets the timezone. */
void chronvs_c3_time_init(void);
/* False after a power loss, until the phone or a manual setting sets it. */
bool chronvs_c3_time_valid(void);
/* Manual setting (Ajustes > Data e hora): local date and time, seconds 0. */
bool chronvs_c3_time_set(const chronvs_time_t *sample);
/* Unix time in seconds (UTC), as sent by Gadgetbridge. */
bool chronvs_c3_time_set_epoch(int64_t seconds);
