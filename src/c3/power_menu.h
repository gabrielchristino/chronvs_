#pragma once

#include <stdbool.h>

/* Quick panel "Desligar": asks for the confirmation screen, which opens on
 * the next poll. Confirming ends Bluetooth and puts the watch in deep sleep. */
void chronvs_c3_power_menu_request(void);
/* Run outside LVGL input dispatch. True while finishing shutdown. */
bool chronvs_c3_power_menu_poll(void);
