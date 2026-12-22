#pragma once

#include "services/phone_notifications.h"

typedef enum {
    CHRONVS_NOTIFICATION_IGNORED,
    CHRONVS_NOTIFICATION_PUT,
    CHRONVS_NOTIFICATION_REMOVE,
    CHRONVS_NOTIFICATION_UPDATE,
} chronvs_notification_action_t;

/* Parses a notify / notify- / notify~ line from Gadgetbridge into message
 * (text decoded to UTF-8, :alias: emoji restored). IGNORED for other lines
 * or invalid fields. Pure, any task. */
chronvs_notification_action_t chronvs_phone_parse_notification(
    const char *line, chronvs_phone_notification_t *message);
