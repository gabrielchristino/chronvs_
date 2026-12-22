#pragma once

#include <stdbool.h>

#define CHRONVS_CALENDAR_MIN_YEAR 2000
#define CHRONVS_CALENDAR_MAX_YEAR 2099

/* Civil dates of 2000..2099 without timezone; pure functions. */

/* Days in a month (leap years included). */
int chronvs_calendar_days(int year, int month);
/* Real date inside 2000..2099 (rejects 31/02, for example). */
bool chronvs_calendar_valid(int year, int month, int day);
/* Days since 2000-01-01; inputs must be valid civil dates. */
int chronvs_calendar_ordinal(int year, int month, int day);
/* Sunday = 0. Does not depend on the RTC weekday register or timezone. */
int chronvs_calendar_weekday(int year, int month, int day);
/* Moves a month forward (+1) or back (-1); false past 2000..2099 or on bad
 * input, leaving year and month as they were. */
bool chronvs_calendar_step(int *year, int *month, int direction);
