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
    assert(chronvs_sleep_duration(20000, -1) == CHRONVS_SLEEP_NIGHT_MAX_S);
    assert(chronvs_sleep_duration(3000, -1) == 3000);
    assert(chronvs_sleep_duration(20000, 3600) == 3600 - CHRONVS_SLEEP_EARLY_S);
    assert(chronvs_sleep_duration(20000, 30000) == CHRONVS_SLEEP_NIGHT_MAX_S);
    /* Too close to the alarm or the morning: stay awake. */
    assert(chronvs_sleep_duration(20000, 200) == 0);
    assert(chronvs_sleep_duration(100, -1) == 0);

    /* PERIODIC: the next Bluetooth window, or 90 s before a closer event. */
    assert(chronvs_sleep_periodic_duration(120, -1) == CHRONVS_LINK_PERIOD_S);
    assert(chronvs_sleep_periodic_duration(120, 3600) == CHRONVS_LINK_PERIOD_S);
    assert(chronvs_sleep_periodic_duration(120, 200) == 200 - CHRONVS_SLEEP_EARLY_S);
    assert(chronvs_sleep_periodic_duration(120, 100) == 0);
    /* After a touch only the time left to the window: touches never postpone it. */
    assert(chronvs_sleep_periodic_duration(80, -1) == 80);
    assert(chronvs_sleep_periodic_duration(20, -1) == 0); /* The window is near: wait awake. */
    assert(chronvs_sleep_periodic_duration(900, -1) == 900);
    assert(chronvs_sleep_periodic_duration(9000, -1) == CHRONVS_LINK_HIBERNATE_PERIOD_S);
    assert(chronvs_sleep_periodic_duration(3600, 1000) == 1000 - CHRONVS_SLEEP_EARLY_S);
    /* ALWAYS steps down while the phone is away; the other modes do not. */
    assert(chronvs_sleep_link_effective(CHRONVS_LINK_ALWAYS, 0) == CHRONVS_LINK_ALWAYS);
    assert(chronvs_sleep_link_effective(CHRONVS_LINK_ALWAYS, CHRONVS_LINK_AWAY_S - 1) == CHRONVS_LINK_ALWAYS);
    assert(chronvs_sleep_link_effective(CHRONVS_LINK_ALWAYS, CHRONVS_LINK_AWAY_S) == CHRONVS_LINK_PERIODIC);
    assert(chronvs_sleep_link_effective(CHRONVS_LINK_SCREEN, 90000) == CHRONVS_LINK_SCREEN);
    assert(!chronvs_sleep_link_hibernates(CHRONVS_LINK_ALWAYS, CHRONVS_LINK_HIBERNATE_S - 1));
    assert(chronvs_sleep_link_hibernates(CHRONVS_LINK_ALWAYS, CHRONVS_LINK_HIBERNATE_S));
    assert(!chronvs_sleep_link_hibernates(CHRONVS_LINK_PERIODIC, 90000));
    /* Away from the phone: every 5 min from the third miss in a row. */
    assert(chronvs_sleep_link_period(0) == 120 && chronvs_sleep_link_period(2) == 120);
    assert(chronvs_sleep_link_period(3) == 300 && chronvs_sleep_link_period(200) == 300);
    assert(chronvs_sleep_periodic_duration(300, -1) == 300);

    /* First window after a deep-sleep wake. */
    assert(chronvs_sleep_window_delay(185, 0, true, false) == 2);
    assert(chronvs_sleep_window_delay(90, 90, false, true) == 2);   /* Glance, stale: connect. */
    assert(chronvs_sleep_window_delay(40, 80, false, true) == 80); /* Glance, fresh: keep plan. */
    assert(chronvs_sleep_window_delay(40, 80, false, false) == 80);
    assert(chronvs_sleep_window_delay(400, -220, false, false) == 5); /* Overdue. */
    assert(chronvs_sleep_window_delay(0, 5000, false, false) == CHRONVS_LINK_PERIOD_S);

    /* Only with the display on: no timer without an event; early by 2%, 90 s at least. */
    assert(chronvs_sleep_screen_duration(-1) == 0);
    assert(chronvs_sleep_screen_duration(28800) == 28800 - 576);
    assert(chronvs_sleep_screen_duration(576) == 576 - CHRONVS_SLEEP_EARLY_S);
    assert(chronvs_sleep_screen_duration(100) == -1);
    assert(chronvs_sleep_screen_duration(90LL * 86400) == CHRONVS_LINK_MAX_SLEEP_S);

    chronvs_sleep_plan_t back;
    assert(chronvs_sleep_plan_unpack(chronvs_sleep_plan_pack(&night), &back));
    assert(back.enabled && back.start == night.start && back.end == night.end);
    assert(!chronvs_sleep_plan_unpack(1u << 23, &back));
    assert(!chronvs_sleep_plan_unpack((1500u << 11), &back));
    puts("sleep plan tests passed");
    return 0;
}
