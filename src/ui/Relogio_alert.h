#pragma once
/* Main loop: shows the oldest pending alert (timer, alarm, reminder or phone
 * calendar event) on the top layer, wakes the display, and dismisses or
 * snoozes it through services/Relogio_service.h. */
void chronvs_Relogio_alert_poll(void);
