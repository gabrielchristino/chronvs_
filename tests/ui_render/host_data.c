/* Data the screens read on the PC, where the generated stubs would return 0:
 * functions that fill structures or return text, and a fixed clock
 * (Tuesday, 22/12/2026 10:09) so dates and the dial look like the watch's. */
#include "c3/phone_features.h"
#include "c3/phone_ota.h"
#include "services/Relogio_service.h"

void chronvs_phone_ota_about(chronvs_phone_ota_about_t *out) {
    *out = (chronvs_phone_ota_about_t){"v0.3.0", "Dec 22 2026", "10:09:00", "ota_0"};
}

bool chronvs_Relogio_time(chronvs_time_t *time) {
    *time = (chronvs_time_t){.second = 30, .minute = 9, .hour = 10, .day = 22, .weekday = 2,
                             .month = 12, .year = 26, .valid = true};
    return true;
}

bool chronvs_phone_status_get(chronvs_phone_status_t *out) {
    *out = (chronvs_phone_status_t){.battery = 82, .charging = false, .ringer = CHRONVS_RINGER_NORMAL};
    return true;
}
