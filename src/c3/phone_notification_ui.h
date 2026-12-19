#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "lvgl.h"

/* Main task: arrival card, unread list after waking, and reply sending. */
void chronvs_c3_notification_ui_poll(void);

/* One shared viewer (list -> detail -> reply) used by the arrival flow and by
 * the Notificações history. detail_id < 0 starts at the list. close() runs
 * when the user goes back from the first page; the host is not deleted. */
void chronvs_notification_view_open(lv_obj_t *host, bool unread_only, int32_t detail_id,
                                    void (*close)(void));
/* Deletes the viewer without calling close(). */
void chronvs_notification_view_close(void);
bool chronvs_notification_view_active(void);
bool chronvs_notification_view_hosted_by(lv_obj_t *host);
