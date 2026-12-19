#pragma once

#include <stdbool.h>
#include <stdint.h>

void chronvs_c3_board_init(void);
void chronvs_c3_backlight(unsigned percent);
bool chronvs_c3_boot_pressed(void);
void chronvs_c3_board_power_off(void) __attribute__((noreturn));
