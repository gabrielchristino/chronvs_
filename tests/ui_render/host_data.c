/* Data the screens read on the PC, where the generated stubs would return 0:
 * functions that fill structures or return text. ui_render.c sets the clock
 * (Tuesday, 22/12/2026 10:09) through the real Relogio service. */
#include "c3/phone_features.h"
#include "c3/phone_ota.h"
#include "services/Relogio_service.h"

void chronvs_phone_ota_about(chronvs_phone_ota_about_t *out) {
    *out = (chronvs_phone_ota_about_t){"v0.3.0", "Dec 22 2026", "10:09:00", "ota_0"};
}


bool chronvs_phone_status_get(chronvs_phone_status_t *out) {
    *out = (chronvs_phone_status_t){.battery = 82, .charging = false, .ringer = CHRONVS_RINGER_NORMAL};
    return true;
}

void chronvs_phone_music_status(chronvs_phone_track_t *track, bool *playing) {
    *track = (chronvs_phone_track_t){{0}, {0}};
    *playing = false;
}
