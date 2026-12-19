#pragma once

#include "services/rtc_service.h"

void chronvs_c3_time_init(void);
void chronvs_c3_time_poll(void);
bool chronvs_c3_time_set(const chronvs_time_t *sample);
bool chronvs_c3_time_set_epoch(int64_t seconds);
