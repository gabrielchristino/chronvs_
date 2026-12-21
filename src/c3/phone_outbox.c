#include "c3/phone_outbox.h"

#include <stdatomic.h>

#include "c3/phone_protocol.h"
#include "c3/phone_time.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

static const char *TAG = "chronvs_phone";

enum { COMMAND_SLOTS = 6 };
static const int64_t COMMAND_LIFETIME_US = 30000000LL;
static const int64_t REPLY_LIFETIME_US = 60000000LL;

typedef struct { chronvs_phone_command_t action; int64_t expires_us; } phone_command_t;

static _Atomic(QueueHandle_t) commands;
static atomic_uint commands_sent;
/* Written by the main task only while reply_pending is false. */
static char reply_line[CHRONVS_PHONE_REPLY_LINE_BYTES];
static atomic_bool reply_pending;
static _Atomic chronvs_reply_state_t reply_state;
static int64_t reply_expires_us;

bool chronvs_c3_phone_send(chronvs_phone_command_t action) {
    if ((unsigned)action >= CHRONVS_PHONE_COMMAND_COUNT) return false;
    if (!commands) commands = xQueueCreate(COMMAND_SLOTS, sizeof(phone_command_t));
    const phone_command_t command = {action, esp_timer_get_time() + COMMAND_LIFETIME_US};
    return commands && xQueueSend(commands, &command, 0) == pdTRUE;
}

uint32_t chronvs_c3_phone_commands_sent(void) { return atomic_load(&commands_sent); }

static bool queue_reply(bool written) {
    if (!written) return false;
    reply_expires_us = esp_timer_get_time() + REPLY_LIFETIME_US;
    reply_state = CHRONVS_REPLY_WAITING;
    reply_pending = true;
    return true;
}

bool chronvs_c3_phone_reply(int32_t id, const char *text) {
    return !reply_pending &&
        queue_reply(chronvs_phone_reply_text(reply_line, sizeof(reply_line), id, text));
}

bool chronvs_c3_phone_sms(const char *phone, const char *text) {
    return !reply_pending &&
        queue_reply(chronvs_phone_sms_text(reply_line, sizeof(reply_line), phone, text));
}

chronvs_reply_state_t chronvs_c3_phone_reply_state(void) { return reply_state; }

bool chronvs_phone_outbox_send(uint16_t connection, chronvs_phone_outbox_write_t write) {
    phone_command_t command;
    if (commands && xQueuePeek(commands, &command, 0) == pdTRUE) {
        const bool expired = command.expires_us <= esp_timer_get_time();
        if (!expired && !write(connection, chronvs_phone_command_text(command.action))) return false;
        xQueueReceive(commands, &command, 0);
        if (!expired) {
            atomic_fetch_add(&commands_sent, 1);
            ESP_LOGI(TAG, "Phone command sent: %u", (unsigned)command.action);
        }
    }
    if (reply_pending) {
        if (reply_expires_us > esp_timer_get_time() && !write(connection, reply_line)) return false;
        const bool sent = reply_expires_us > esp_timer_get_time();
        ESP_LOGI(TAG, "Reply or SMS %s", sent ? "sent" : "expired");
        reply_state = sent ? CHRONVS_REPLY_SENT : CHRONVS_REPLY_EXPIRED;
        reply_pending = false;
    }
    return true;
}

bool chronvs_phone_outbox_waiting(void) {
    const QueueHandle_t queue = commands;
    return reply_pending || (queue && uxQueueMessagesWaiting(queue) != 0);
}

bool chronvs_phone_outbox_discard_expired(int64_t now) {
    if (reply_pending && reply_expires_us <= now) {
        reply_state = CHRONVS_REPLY_EXPIRED;
        reply_pending = false;
    }
    if (reply_pending) return true;
    const QueueHandle_t queue = commands;
    phone_command_t command;
    while (queue && xQueuePeek(queue, &command, 0) == pdTRUE) {
        if (command.expires_us > now) return true;
        xQueueReceive(queue, &command, 0);
    }
    return false;
}

void chronvs_phone_outbox_clear(void) {
    if (commands) xQueueReset(commands);
    if (reply_pending) reply_state = CHRONVS_REPLY_EXPIRED;
    reply_pending = false;
}
