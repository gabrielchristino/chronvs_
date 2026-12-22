#include <assert.h>
#include <stdio.h>

#include "c3/sleep_plan.h"

int main(void) {
    const chronvs_sleep_plan_t night = {true, 23 * 60, 7 * 60};
    assert(chronvs_sleep_in_window(&night, 23 * 60));
    assert(chronvs_sleep_in_window(&night, 2 * 60));
    assert(chronvs_sleep_in_window(&night, 7 * 60 - 1));
    assert(!chronvs_sleep_in_window(&night, 7 * 60));
    assert(!chronvs_sleep_in_window(&night, 22 * 60 + 59));
    const chronvs_sleep_plan_t day = {true, 13 * 60, 14 * 60};
    assert(chronvs_sleep_in_window(&day, 13 * 60 + 30) && !chronvs_sleep_in_window(&day, 14 * 60));
    const chronvs_sleep_plan_t off = {false, 23 * 60, 7 * 60}, empty = {true, 600, 600};
    assert(!chronvs_sleep_in_window(&off, 0) && !chronvs_sleep_in_window(&empty, 600));

    /* 23:30:20 -> 07:00 is 7 h 29 min 40 s. */
    assert(chronvs_sleep_seconds_to_end(&night, 23 * 60 + 30, 20) == 7 * 3600 + 29 * 60 + 40);
    assert(chronvs_sleep_seconds_to_end(&night, 12 * 60, 0) == 0);

    /* No event: sleep to the end. Alarm first: wake 90 s before it. */
    assert(chronvs_sleep_duration(20000, -1) == 20000);
    assert(chronvs_sleep_duration(20000, 3600) == 3600 - CHRONVS_SLEEP_EARLY_S);
    assert(chronvs_sleep_duration(20000, 30000) == 20000);
    /* Too close to the alarm or the morning: stay awake. */
    assert(chronvs_sleep_duration(20000, 200) == 0);
    assert(chronvs_sleep_duration(100, -1) == 0);

    /* ECO: the next Bluetooth window, or 90 s before a closer event. */
    assert(chronvs_sleep_eco_duration(-1) == CHRONVS_ECO_PERIOD_S);
    assert(chronvs_sleep_eco_duration(3600) == CHRONVS_ECO_PERIOD_S);
    assert(chronvs_sleep_eco_duration(200) == 200 - CHRONVS_SLEEP_EARLY_S);
    assert(chronvs_sleep_eco_duration(100) == 0);

    chronvs_sleep_plan_t back;
    assert(chronvs_sleep_plan_unpack(chronvs_sleep_plan_pack(&night), &back));
    assert(back.enabled && back.start == night.start && back.end == night.end);
    assert(!chronvs_sleep_plan_unpack(1u << 23, &back));
    assert(!chronvs_sleep_plan_unpack((1500u << 11), &back));
    puts("sleep plan tests passed");
    return 0;
}
