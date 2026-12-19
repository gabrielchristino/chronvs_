#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "lvgl.h"

/* Compact C3 only: read-only Gadgetbridge events of one local day. */
void chronvs_Calendario_phone_open(lv_obj_t *parent, int year, int month, int day);
bool chronvs_Calendario_phone_active(void);
void chronvs_Calendario_phone_poll(void);
/* Bit d (1..31) marks days of the month covered by a phone event. */
uint32_t chronvs_Calendario_phone_month_mask(int year, int month);
