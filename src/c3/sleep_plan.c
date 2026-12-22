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
    return target >= CHRONVS_SLEEP_MIN_S ? (uint32_t)target : 0;
}

uint32_t chronvs_sleep_eco_duration(int64_t next_event) {
    int64_t target = CHRONVS_ECO_PERIOD_S;
    if (next_event >= 0 && next_event - CHRONVS_SLEEP_EARLY_S < target) target = next_event - CHRONVS_SLEEP_EARLY_S;
    return target >= CHRONVS_ECO_MIN_S ? (uint32_t)target : 0;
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
