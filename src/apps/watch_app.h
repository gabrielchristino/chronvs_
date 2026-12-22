#pragma once

#include "core/app_manager.h"
#include "services/rtc_service.h"

extern const chronvs_app_t chronvs_watch_app;

/* Redraws time and weather on the watch face when it is visible and the
 * display is on (the face is otherwise static). */
void chronvs_watch_app_refresh(void);
