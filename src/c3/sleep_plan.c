#include "c3/sleep_plan.h"

bool chronvs_sleep_plan_valid(const chronvs_sleep_plan_t *plan) {
    return plan && plan->start < 1440 && plan->end < 1440;
}

bool chronvs_sleep_in_window(const chronvs_sleep_plan_t *plan, unsigned minute) {
    if (!chronvs_sleep_plan_valid(plan) || !plan->enabled || plan->start == plan->end || minute >= 1440)
        return false;
    if (plan->start < plan->end) return minute >= plan->start && minute < plan->end;
    return minute >= plan->start || minute < plan->end;
}

uint32_t chronvs_sleep_seconds_to_end(const chronvs_sleep_plan_t *plan, unsigned minute, unsigned second) {
    if (!chronvs_sleep_in_window(plan, minute) || second > 59) return 0;
    const unsigned minutes = (plan->end + 1440 - minute) % 1440;
    return minutes * 60u - second;
}

uint32_t chronvs_sleep_duration(uint32_t to_end, int64_t next_event) {
    int64_t target = to_end;
    if (next_event >= 0 && next_event - CHRONVS_SLEEP_EARLY_S < target) target = next_event - CHRONVS_SLEEP_EARLY_S;
    if (target < CHRONVS_SLEEP_MIN_S) return 0;
    return target > CHRONVS_SLEEP_NIGHT_MAX_S ? CHRONVS_SLEEP_NIGHT_MAX_S : (uint32_t)target;
}

uint32_t chronvs_sleep_window_delay(int64_t since_last, int64_t to_next, bool timer_wake, bool glance) {
    if (timer_wake) return 2;
    if (glance && since_last >= CHRONVS_LINK_FRESH_S) return 2;
    if (to_next < 5) return 5;
    return to_next > CHRONVS_LINK_PERIOD_S ? CHRONVS_LINK_PERIOD_S : (uint32_t)to_next;
}

uint32_t chronvs_sleep_link_period(unsigned misses) {
    return misses >= CHRONVS_LINK_AWAY_MISSES ? CHRONVS_LINK_AWAY_PERIOD_S : CHRONVS_LINK_PERIOD_S;
}

uint32_t chronvs_sleep_periodic_duration(int64_t to_window, int64_t next_event) {
    int64_t target = to_window > CHRONVS_LINK_HIBERNATE_PERIOD_S ? CHRONVS_LINK_HIBERNATE_PERIOD_S : to_window;
    if (next_event >= 0 && next_event - CHRONVS_SLEEP_EARLY_S < target) target = next_event - CHRONVS_SLEEP_EARLY_S;
    return target >= CHRONVS_LINK_MIN_S ? (uint32_t)target : 0;
}

chronvs_link_mode_t chronvs_sleep_link_effective(chronvs_link_mode_t chosen, int64_t away_s) {
    return chosen == CHRONVS_LINK_ALWAYS && away_s >= CHRONVS_LINK_AWAY_S ? CHRONVS_LINK_PERIODIC : chosen;
}

bool chronvs_sleep_link_hibernates(chronvs_link_mode_t chosen, int64_t away_s) {
    return chosen == CHRONVS_LINK_ALWAYS && away_s >= CHRONVS_LINK_HIBERNATE_S;
}

int32_t chronvs_sleep_screen_duration(int64_t next_event) {
    if (next_event < 0) return 0;
    const int64_t drift = next_event / 50;
    const int64_t target = next_event - (drift > CHRONVS_SLEEP_EARLY_S ? drift : CHRONVS_SLEEP_EARLY_S);
    if (target < CHRONVS_LINK_MIN_S) return -1;
    return target > CHRONVS_LINK_MAX_SLEEP_S ? CHRONVS_LINK_MAX_SLEEP_S : (int32_t)target;
}

uint32_t chronvs_sleep_plan_pack(const chronvs_sleep_plan_t *plan) {
    return (plan->enabled ? 1u << 22 : 0) | ((uint32_t)(plan->start & 0x7FF) << 11) | (plan->end & 0x7FF);
}

bool chronvs_sleep_plan_unpack(uint32_t value, chronvs_sleep_plan_t *plan) {
    const chronvs_sleep_plan_t result = {(value >> 22) & 1, (value >> 11) & 0x7FF, value & 0x7FF};
    if (value >> 23 || !chronvs_sleep_plan_valid(&result)) return false;
    *plan = result;
    return true;
}
