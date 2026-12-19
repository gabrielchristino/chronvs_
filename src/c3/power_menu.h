#pragma once

#include <stdbool.h>

void chronvs_c3_power_menu_request(void);
/* Run outside LVGL input dispatch. True while finishing shutdown. */
bool chronvs_c3_power_menu_poll(void);
