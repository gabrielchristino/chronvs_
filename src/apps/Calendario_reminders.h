#pragma once
#include "lvgl.h"

/* Lembretes page of the Calendario app: list of one day's reminders, detail,
 * and creation (title in the shared editor, then hour and minute). Data is
 * kept by services/Relogio_service.h. LVGL task only. */

/* Opens the page for a date (year 2000..2099) over parent; ignored while
 * the page is already open. Deleting parent closes it. */
void chronvs_Calendario_reminders_open(lv_obj_t *parent, int year, int month, int day);
bool chronvs_Calendario_reminders_active(void);
/* Calendario timer tick (rate-limited to 20 ms): rebuilds after reminder
 * changes and refreshes the title editor and the hour/minute caption. */
void chronvs_Calendario_reminders_poll(void);
