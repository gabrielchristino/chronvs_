#pragma once

/* Main loop: while a firmware update arrives over Bluetooth, shows its
 * progress on the top layer and keeps the display on; after a failure, shows
 * it for a few seconds (docs/ota.md). */
void chronvs_c3_ota_ui_poll(void);
