/* Data the screens read on the PC, where the generated stubs would return 0:
 * functions that fill structures or return text. ui_render.c sets the clock
 * (Tuesday, 22/12/2026 10:09) through the real Relogio service. */
#include <stdlib.h>

#include "c3/phone_features.h"
#include "c3/phone_ota.h"
#include "services/Relogio_service.h"

void chronvs_phone_ota_about(chronvs_phone_ota_about_t *out) {
    *out = (chronvs_phone_ota_about_t){"v0.3.0", "Dec 22 2026", "10:09:00", "ota_0"};
}


bool chronvs_phone_status_get(chronvs_phone_status_t *out) {
    /* CHRONVS_RINGER=1 or 2 renders the vibrate or silent symbol. */
    const char *ringer = getenv("CHRONVS_RINGER");
    *out = (chronvs_phone_status_t){.battery = 82, .charging = false,
                                    .ringer = ringer ? (chronvs_ringer_t)atoi(ringer) : CHRONVS_RINGER_NORMAL,
                                    .alarm_minute = 14187990 /* 22/12/2026 18:30 */};
    return true;
}

void chronvs_phone_music_status(chronvs_phone_track_t *track, bool *playing) {
    *track = (chronvs_phone_track_t){{0}, {0}};
    *playing = false;
}

/* The watch-face photo: a made-up sunset gradient (photo id 7), RGB565 with
 * the LV_COLOR_16_SWAP byte order the flash copy has. */
#include "c3/phone_photo.h"
const void *chronvs_phone_photo_background(uint32_t id) {
    static uint8_t pixels[240 * 240 * 2];
    static bool made;
    if (id != 7) return NULL;
    if (!made) {
        for (int y = 0; y < 240; ++y)
            for (int x = 0; x < 240; ++x) {
                const int r = 40 + y * 200 / 240, g = 30 + (y * y / 240) * 120 / 240 + x / 8, b = 120 - y * 90 / 240;
                const uint16_t pixel = (uint16_t)((r & 0xf8) << 8 | (g & 0xfc) << 3 | b >> 3);
                pixels[(y * 240 + x) * 2] = (uint8_t)(pixel >> 8);
                pixels[(y * 240 + x) * 2 + 1] = (uint8_t)pixel;
            }
        made = true;
    }
    return pixels;
}
