#include "c3/phone_time.h"

#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "c3/phone_call.h"
#include "c3/phone_features.h"
#include "c3/phone_notification_protocol.h"
#include "c3/phone_protocol.h"
#include "c3/time.h"
#include "core/app_manager.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
#include "services/wifi_session_service.h"
#include "ui/system_ui.h"

static const char *TAG = "chronvs_phone";
static const char name[] = "Bangle.js Chronvs";
static const ble_uuid128_t uart_service = BLE_UUID128_INIT(
    0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0, 0x93, 0xf3, 0xa3, 0xb5, 0x01, 0x00, 0x40, 0x6e);
static const ble_uuid128_t uart_receive = BLE_UUID128_INIT(
    0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0, 0x93, 0xf3, 0xa3, 0xb5, 0x02, 0x00, 0x40, 0x6e);
static const ble_uuid128_t uart_notify = BLE_UUID128_INIT(
    0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0, 0x93, 0xf3, 0xa3, 0xb5, 0x03, 0x00, 0x40, 0x6e);

static QueueHandle_t timestamps;
static _Atomic(QueueHandle_t) commands;
static chronvs_phone_rx_t receiver;
static _Atomic chronvs_phone_time_status_t status;
static atomic_bool running, stop_requested, keep_link;
static atomic_int connection_handle = BLE_HS_CONN_HANDLE_NONE;
static atomic_bool subscribed, find_ack;
static uint16_t notify_handle;
static bool requested, received_time, window_manual, controls_visible;
static int64_t next_window_us, next_live_attempt_us, next_command_attempt_us;
static uint8_t addr_type;

/* Link policy, chosen at build time for measurements on the board:
 * 0 = 15 s window every 3 min (default), 1 = longer periodic window,
 * 2 = periodic window that keeps an established link with a slow interval. */
#ifndef CHRONVS_PHONE_LINK_MODE
#define CHRONVS_PHONE_LINK_MODE 0
#endif
#ifndef CHRONVS_PHONE_WINDOW_MS
#define CHRONVS_PHONE_WINDOW_MS (CHRONVS_PHONE_LINK_MODE == 1 ? 45000 : 15000)
#endif
enum { MANUAL_WINDOW_MS = 60000, PERIODIC_WINDOW_MS = CHRONVS_PHONE_WINDOW_MS };
static const bool KEEP_LINK_MODE = CHRONVS_PHONE_LINK_MODE == 2;
/* Window statistics for the serial log (session task writes, BLE task stamps). */
static int64_t window_started_us;
static _Atomic int64_t connected_us, subscribed_at_us;
static unsigned windows_total, windows_connected;
static int64_t connect_delay_total_ms;
#ifndef CHRONVS_PHONE_PERIOD_MS
/* 3 min since 19/12/2026 (was 5 min); chosen by the user after bench tests. */
#define CHRONVS_PHONE_PERIOD_MS 180000
#endif
static const int64_t PERIOD_US = CHRONVS_PHONE_PERIOD_MS * 1000LL;
/* Written by the main task only while reply_pending is false. */
static char reply_line[CHRONVS_PHONE_REPLY_LINE_BYTES];
/* Internal heap needed before starting NimBLE (see chronvs_c3_phone_time_poll). */
enum { BLE_MIN_FREE_BYTES = 46000, BLE_MIN_BLOCK_BYTES = 20000 };
static int64_t memory_retry_us;
static atomic_uint commands_sent;

uint32_t chronvs_c3_phone_commands_sent(void) { return atomic_load(&commands_sent); }
static int64_t next_calendar_sync_us; /* 0: at the first ready connection. */
static atomic_bool reply_pending;
static _Atomic chronvs_reply_state_t reply_state;
static int64_t reply_expires_us;
typedef struct { chronvs_phone_command_t action; int64_t expires_us; } phone_command_t;
enum { SESSION_PERIODIC, SESSION_MANUAL, SESSION_CONTROLS, SESSION_COMMAND };

static void handle_line(const char *line) {
    ESP_LOGD(TAG, "RX %u bytes: %.56s", (unsigned)strlen(line), line);
    int64_t seconds;
    if (!received_time && chronvs_phone_parse_time(line, &seconds)) {
        xQueueOverwrite(timestamps, &seconds);
        received_time = true;
        return;
    }
    chronvs_phone_notification_t message;
    switch (chronvs_phone_parse_notification(line, &message)) {
        case CHRONVS_NOTIFICATION_PUT:
            chronvs_phone_notifications_put(&message);
            ESP_LOGI(TAG, "Notification received from %s (reply %s)", message.source,
                     message.reply ? "available" : "not offered");
            return;
        case CHRONVS_NOTIFICATION_REMOVE:
            chronvs_phone_notifications_remove(message.id);
            return;
        case CHRONVS_NOTIFICATION_UPDATE:
            chronvs_phone_notifications_update(&message);
            return;
        case CHRONVS_NOTIFICATION_IGNORED:
            break;
    }
    chronvs_phone_feature_t feature;
    if (chronvs_phone_feature_parse(line, &feature)) {
        chronvs_phone_features_receive(&feature);
        if (feature.kind == CHRONVS_PHONE_FEATURE_FIND) find_ack = feature.data.active;
    } else if (strstr(line, "\"t\":\"weather\"")) {
        /* Weather the parser refused (missing field, unknown code...). */
        ESP_LOGW(TAG, "Weather not accepted: %.160s", line);
    }
}

static int uart_access(uint16_t connection, uint16_t attribute,
                       struct ble_gatt_access_ctxt *context, void *arg) {
    (void)connection;
    (void)attribute;
    (void)arg;
    if (context->op != BLE_GATT_ACCESS_OP_WRITE_CHR || stop_requested) return 0;
    for (const struct os_mbuf *part = context->om; part; part = SLIST_NEXT(part, om_next)) {
        for (uint16_t i = 0; i < part->om_len; ++i) {
            const unsigned dropped = receiver.dropped;
            const char *line = chronvs_phone_feed(&receiver, part->om_data[i]);
            if (line) handle_line(line);
            else if (receiver.dropped != dropped) ESP_LOGW(TAG, "RX line over %u bytes dropped",
                                                           (unsigned)sizeof(receiver.line) - 1);
        }
    }
    return 0;
}

static const struct ble_gatt_svc_def services[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY, .uuid = &uart_service.u,
        .characteristics = (struct ble_gatt_chr_def[]) {
            {.uuid = &uart_receive.u, .access_cb = uart_access,
             .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP},
            {.uuid = &uart_notify.u, .access_cb = uart_access, .flags = BLE_GATT_CHR_F_NOTIFY,
             .val_handle = &notify_handle},
            {0},
        },
    },
    {0},
};

static int gap_event(struct ble_gap_event *event, void *arg);

static void advertise(void) {
    if (stop_requested) return;
    const struct ble_gap_adv_params parameters = {
        .conn_mode = BLE_GAP_CONN_MODE_UND, .disc_mode = BLE_GAP_DISC_MODE_GEN,
    };
    if (ble_gap_adv_start(addr_type, NULL, BLE_HS_FOREVER, &parameters, gap_event, NULL)) {
        status = CHRONVS_PHONE_ERROR;
        return;
    }
    if (status != CHRONVS_PHONE_SYNCED) status = CHRONVS_PHONE_SEARCHING;
    ESP_LOGI(TAG, "Advertising as %s", name);
}

static int gap_event(struct ble_gap_event *event, void *arg) {
    (void)arg;
    if (stop_requested) return 0;
    if (event->type == BLE_GAP_EVENT_CONNECT && event->connect.status == 0) {
        connection_handle = event->connect.conn_handle;
        receiver.length = 0;
        receiver.overflow = false;
        if (status != CHRONVS_PHONE_SYNCED) status = CHRONVS_PHONE_CONNECTED;
        const int64_t now = esp_timer_get_time();
        if (!connected_us) connected_us = now;
        ESP_LOGI(TAG, "Bluetooth peer connected after %lld ms", (now - window_started_us) / 1000);
    } else if (event->type == BLE_GAP_EVENT_SUBSCRIBE && event->subscribe.attr_handle == notify_handle) {
        subscribed = event->subscribe.cur_notify;
        if (subscribed && !subscribed_at_us) subscribed_at_us = esp_timer_get_time();
        ESP_LOGI(TAG, "UART notify %s after %lld ms", subscribed ? "on" : "off",
                 (esp_timer_get_time() - window_started_us) / 1000);
    } else if (event->type == BLE_GAP_EVENT_CONN_UPDATE) {
        struct ble_gap_conn_desc desc;
        if (!ble_gap_conn_find(event->conn_update.conn_handle, &desc))
            ESP_LOGI(TAG, "Link parameters: status=%d interval=%u.%02u ms latency=%u timeout=%u ms",
                     event->conn_update.status, desc.conn_itvl * 125 / 100, desc.conn_itvl * 125 % 100,
                     desc.conn_latency, desc.supervision_timeout * 10);
    } else if (event->type == BLE_GAP_EVENT_CONNECT || event->type == BLE_GAP_EVENT_DISCONNECT) {
        if (event->type == BLE_GAP_EVENT_DISCONNECT)
            ESP_LOGI(TAG, "Bluetooth peer disconnected: reason=0x%03x after %lld ms",
                     event->disconnect.reason, (esp_timer_get_time() - window_started_us) / 1000);
        else ESP_LOGI(TAG, "Bluetooth connection failed: status=%d", event->connect.status);
        subscribed = false;
        connection_handle = BLE_HS_CONN_HANDLE_NONE;
        advertise();
    }
    return 0;
}

static void host_sync(void) {
    if (stop_requested) return;
    const struct ble_hs_adv_fields announcement = {
        .flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP,
        .name = (const uint8_t *)name, .name_len = sizeof(name) - 1, .name_is_complete = 1,
    };
    const struct ble_hs_adv_fields scan_response = {
        .uuids128 = &uart_service, .num_uuids128 = 1, .uuids128_is_complete = 1,
    };
    if (ble_hs_util_ensure_addr(0) || ble_hs_id_infer_auto(0, &addr_type) ||
        ble_gap_adv_set_fields(&announcement) || ble_gap_adv_rsp_set_fields(&scan_response)) {
        status = CHRONVS_PHONE_ERROR;
        return;
    }
    advertise();
}

static void host_task(void *owner) {
    nimble_port_run();
    xTaskNotifyGive(owner);
    vTaskDelete(NULL);
}

static bool send_line(uint16_t connection, const char *line) {
    const size_t mtu = ble_att_mtu(connection);
    if (mtu < 23) return false;
    for (size_t remaining = strlen(line); remaining;) {
        const size_t chunk = remaining < mtu - 3 ? remaining : mtu - 3;
        struct os_mbuf *packet = ble_hs_mbuf_from_flat(line, chunk);
        if (!packet || ble_gatts_notify_custom(connection, notify_handle, packet) != 0) return false;
        line += chunk;
        remaining -= chunk;
    }
    return true;
}

static void send_pending(uint16_t connection, bool *request_weather) {
    phone_command_t command;
    if (commands && xQueuePeek(commands, &command, 0) == pdTRUE) {
        const bool expired = command.expires_us <= esp_timer_get_time();
        if (!expired && !send_line(connection, chronvs_phone_command_text(command.action))) return;
        xQueueReceive(commands, &command, 0);
        if (!expired) {
            atomic_fetch_add(&commands_sent, 1);
            ESP_LOGI(TAG, "Phone command sent: %u", (unsigned)command.action);
        }
    }
    if (reply_pending) {
        if (reply_expires_us > esp_timer_get_time() && !send_line(connection, reply_line)) return;
        const bool sent = reply_expires_us > esp_timer_get_time();
        ESP_LOGI(TAG, "Reply or SMS %s", sent ? "sent" : "expired");
        reply_state = sent ? CHRONVS_REPLY_SENT : CHRONVS_REPLY_EXPIRED;
        reply_pending = false;
    }
    if (atomic_exchange(&find_ack, false)) {
        int8_t rssi;
        char message[100];
        if (!ble_gap_conn_rssi(connection, &rssi))
            snprintf(message, sizeof(message),
                "{\"t\":\"info\",\"msg\":\"Chronvs ao alcance (%d dBm)\"}\r\n", (int)rssi);
        else snprintf(message, sizeof(message), "{\"t\":\"info\",\"msg\":\"Chronvs ao alcance\"}\r\n");
        if (!send_line(connection, message)) find_ack = true;
    }
    if (*request_weather && send_line(connection, "{\"t\":\"weather\",\"v\":1}\r\n"))
        *request_weather = false;
    /* Gadgetbridge resends only events it has not marked as sent; listing
     * the events the watch holds makes it resend the missing ones. Once
     * after boot, every 6 h, and whenever the phone asks. */
    const int64_t now = esp_timer_get_time();
    if (chronvs_phone_calendar_sync_requested()) next_calendar_sync_us = 0;
    if (now >= next_calendar_sync_us) {
        int32_t ids[CHRONVS_PHONE_EVENT_LIMIT];
        unsigned count = 0;
        chronvs_phone_event_t event;
        while (count < CHRONVS_PHONE_EVENT_LIMIT && chronvs_phone_calendar_get(count, &event))
            ids[count++] = event.id;
        char line[64 + CHRONVS_PHONE_EVENT_LIMIT * 12];
        if (chronvs_phone_calendar_sync_text(line, sizeof(line), ids, count) &&
            send_line(connection, line)) {
            next_calendar_sync_us = now + 6LL * 3600 * 1000000;
            ESP_LOGI(TAG, "Calendar sync requested with %u event(s) on the watch", count);
        }
    }
}

static bool commands_waiting(void) {
    const QueueHandle_t queue = commands;
    return reply_pending || (queue && uxQueueMessagesWaiting(queue) != 0);
}

/* Called by the main task after the session worker has exited. During a
 * session only the worker removes commands. */
static bool discard_expired_commands(int64_t now) {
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

static bool run_session(unsigned kind) {
    const uint32_t caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    const esp_err_t result = nimble_port_init();
    if (result != ESP_OK) {
        ESP_LOGE(TAG, "NimBLE init: %s; free=%u, largest=%u", esp_err_to_name(result),
                 (unsigned)heap_caps_get_free_size(caps), (unsigned)heap_caps_get_largest_free_block(caps));
        return false;
    }
    window_started_us = esp_timer_get_time();
    connected_us = subscribed_at_us = 0;
    ble_hs_cfg.sync_cb = host_sync;
    ble_svc_gap_init();
    ble_svc_gatt_init();
    const bool started = !ble_svc_gap_device_name_set(name) &&
        !ble_gatts_count_cfg(services) && !ble_gatts_add_svcs(services) &&
        xTaskCreate(host_task, "phone_ble", CONFIG_BT_NIMBLE_HOST_TASK_STACK_SIZE,
                    xTaskGetCurrentTaskHandle(), 5, NULL) == pdPASS;
    if (started) {
        const unsigned duration_ms = kind == SESSION_MANUAL ? MANUAL_WINDOW_MS : PERIODIC_WINDOW_MS;
        int64_t expiry = esp_timer_get_time() + (int64_t)duration_ms * 1000;
        int64_t subscribed_us = 0, weather_requested_us = 0;
        bool request_weather = true, slow_link_requested = false;
        while (!stop_requested && status != CHRONVS_PHONE_ERROR) {
            const uint16_t connection = connection_handle;
            const int64_t now = esp_timer_get_time();
            const bool ready = subscribed && connection != BLE_HS_CONN_HANDLE_NONE;
            const bool keep = KEEP_LINK_MODE && kind != SESSION_MANUAL;
            const bool foreground = keep_link;
            /* Keep mode yields the radio to a Wi-Fi session (NTP/Clima). */
            if (keep && chronvs_wifi_session_active()) {
                ESP_LOGI(TAG, "Bluetooth link yields to Wi-Fi");
                break;
            }
            /* Keep mode re-advertises for one window after losing the link. */
            if (keep && ready) expiry = now + (int64_t)PERIODIC_WINDOW_MS * 1000;
            if (now >= expiry && !(foreground && ready)) break;
            if (kind == SESSION_CONTROLS && !foreground && !commands_waiting()) break;
            if (ready) {
                if (!subscribed_us) subscribed_us = now;
                /* Android subscribes before its initialization transaction ends. */
                if (now - subscribed_us >= 1500000) {
                    if (request_weather) weather_requested_us = now;
                    send_pending(connection, &request_weather);
                }
                if (keep && !slow_link_requested && now - subscribed_us >= 5000000) {
                    /* 0.75-1 s interval, two skipped events, 10 s supervision. */
                    const struct ble_gap_upd_params slow = {
                        .itvl_min = 600, .itvl_max = 800, .latency = 2,
                        .supervision_timeout = 1000, .min_ce_len = 0, .max_ce_len = 0,
                    };
                    const int result = ble_gap_update_params(connection, &slow);
                    ESP_LOGI(TAG, "Slow link requested: %d", result);
                    slow_link_requested = true;
                }
                if (keep && weather_requested_us && now - weather_requested_us >= 1800000000LL)
                    request_weather = true;
            } else {
                subscribed_us = 0;
                request_weather = true;
                slow_link_requested = false;
            }
            vTaskDelay(pdMS_TO_TICKS(100));
        }
        if (!stop_requested && status != CHRONVS_PHONE_SYNCED && status != CHRONVS_PHONE_ERROR)
            status = CHRONVS_PHONE_EXPIRED;
        stop_requested = true;
        if (nimble_port_stop() != 0) {
            ESP_LOGE(TAG, "Could not stop NimBLE");
            return false;
        }
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    }
    const bool stopped = nimble_port_deinit() == ESP_OK;
    subscribed = false;
    connection_handle = BLE_HS_CONN_HANDLE_NONE;
    if (started && stopped) {
        const int64_t first = connected_us, ready_at = subscribed_at_us;
        ++windows_total;
        if (ready_at) {
            ++windows_connected;
            connect_delay_total_ms += (ready_at - window_started_us) / 1000;
        }
        ESP_LOGI(TAG, "Bluetooth window closed: kind=%u mode=%d open=%lld ms connect=%lld ms ready=%lld ms; "
                 "ready windows %u/%u, mean ready %lld ms; free internal=%u largest=%u min=%u",
                 kind, CHRONVS_PHONE_LINK_MODE, (esp_timer_get_time() - window_started_us) / 1000,
                 first ? (first - window_started_us) / 1000 : -1LL,
                 ready_at ? (ready_at - window_started_us) / 1000 : -1LL,
                 windows_connected, windows_total,
                 windows_connected ? connect_delay_total_ms / windows_connected : -1LL,
                 (unsigned)heap_caps_get_free_size(caps), (unsigned)heap_caps_get_largest_free_block(caps),
                 (unsigned)heap_caps_get_minimum_free_size(caps));
    }
    return stopped && started;
}

static void session_task(void *arg) {
    if (!run_session((uintptr_t)arg)) {
        status = CHRONVS_PHONE_ERROR;
        ESP_LOGE(TAG, "Bluetooth session failed");
    }
    running = false;
    vTaskDelete(NULL);
}

void chronvs_c3_phone_time_start(void) {
    if (requested || (running && window_manual && !stop_requested)) return;
    requested = true;
}

void chronvs_c3_phone_controls_set_visible(bool visible) { controls_visible = visible; }

bool chronvs_c3_phone_send(chronvs_phone_command_t action) {
    if ((unsigned)action >= CHRONVS_PHONE_COMMAND_COUNT) return false;
    if (!commands) commands = xQueueCreate(6, sizeof(phone_command_t));
    const phone_command_t command = {action, esp_timer_get_time() + 30000000LL};
    return commands && xQueueSend(commands, &command, 0) == pdTRUE;
}

bool chronvs_c3_phone_reply(int32_t id, const char *text) {
    if (reply_pending || !chronvs_phone_reply_text(reply_line, sizeof(reply_line), id, text)) return false;
    reply_expires_us = esp_timer_get_time() + 60000000LL;
    reply_state = CHRONVS_REPLY_WAITING;
    reply_pending = true;
    return true;
}

bool chronvs_c3_phone_sms(const char *phone, const char *text) {
    if (reply_pending || !chronvs_phone_sms_text(reply_line, sizeof(reply_line), phone, text)) return false;
    reply_expires_us = esp_timer_get_time() + 60000000LL;
    reply_state = CHRONVS_REPLY_WAITING;
    reply_pending = true;
    return true;
}

chronvs_reply_state_t chronvs_c3_phone_reply_state(void) { return reply_state; }

bool chronvs_c3_phone_connected(void) { return subscribed && !stop_requested; }

void chronvs_c3_phone_sync_stop(void) {
    requested = false;
    controls_visible = false;
    keep_link = false;
    stop_requested = true;
    status = CHRONVS_PHONE_IDLE;
    if (timestamps) xQueueReset(timestamps);
    if (commands) xQueueReset(commands);
    if (reply_pending) reply_state = CHRONVS_REPLY_EXPIRED;
    reply_pending = false;
}

void chronvs_c3_phone_time_cancel(void) {
    requested = false;
    if (!window_manual) return;
    stop_requested = true;
    status = CHRONVS_PHONE_IDLE;
    if (timestamps) xQueueReset(timestamps);
}

/* Apps whose content comes from, or goes to, the phone. */
static bool phone_app_visible(void) {
    static const char *const ids[] = {"music", "find_phone", "notifications",
                                      "Calendario", "Relogio", "weather", "sms"};
    const char *active = chronvs_app_active_id();
    if (!active) return false;
    for (unsigned i = 0; i < sizeof(ids) / sizeof(ids[0]); ++i)
        if (!strcmp(active, ids[i])) return true;
    return false;
}

void chronvs_c3_phone_time_poll(void) {
    int64_t seconds;
    if (timestamps && xQueueReceive(timestamps, &seconds, 0) == pdTRUE &&
        status != CHRONVS_PHONE_EXPIRED && !stop_requested) {
        const bool set = chronvs_c3_time_set_epoch(seconds);
        status = set ? CHRONVS_PHONE_SYNCED : CHRONVS_PHONE_ERROR;
        if (set) ESP_LOGI(TAG, "Time synchronized from Gadgetbridge");
    }
    const int64_t now = esp_timer_get_time();
    chronvs_phone_features_poll();
    /* A call keeps the link so the watch can answer, reject or end it. Apps
     * that show or send phone data keep it while on screen with the display on. */
    const bool foreground = ((controls_visible || phone_app_visible()) &&
                             !chronvs_system_ui_display_is_off()) ||
        chronvs_c3_phone_call_active();
    if (foreground && !keep_link) next_live_attempt_us = now;
    keep_link = foreground;
    if (!next_window_us) next_window_us = now + PERIOD_US;
    if (running) return;
    const bool queued = discard_expired_commands(now) && now >= next_command_attempt_us;
    const bool periodic = now >= next_window_us;
    if ((!requested && !queued && !periodic && !(foreground && now >= next_live_attempt_us)) ||
        chronvs_wifi_session_active() || now < memory_retry_us) return;
    /* NimBLE asserts (and resets the watch) when it cannot allocate its
     * mutexes, e.g. right after a Wi-Fi/TLS session. A healthy start had
     * 51 KB free with a 25 KB block; wait until the heap recovers. */
    const uint32_t caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    const size_t free_bytes = heap_caps_get_free_size(caps);
    const size_t largest = heap_caps_get_largest_free_block(caps);
    if (free_bytes < BLE_MIN_FREE_BYTES || largest < BLE_MIN_BLOCK_BYTES) {
        ESP_LOGW(TAG, "Bluetooth window postponed: free internal=%u largest=%u",
                 (unsigned)free_bytes, (unsigned)largest);
        memory_retry_us = now + 2000000LL;
        return;
    }
    const unsigned kind = requested ? SESSION_MANUAL : periodic ? SESSION_PERIODIC :
        foreground ? SESSION_CONTROLS : SESSION_COMMAND;
    next_window_us = now + PERIOD_US;
    /* A lost link may retry promptly; a phone that cannot connect gets a
     * pause between its bounded discovery windows. */
    next_live_attempt_us = now + 20000000LL;
    next_command_attempt_us = now + 2000000LL;
    window_manual = kind == SESSION_MANUAL;
    requested = false;
    status = CHRONVS_PHONE_WAITING;
    if (!timestamps) timestamps = xQueueCreate(1, sizeof(seconds));
    if (!timestamps) {
        status = CHRONVS_PHONE_ERROR;
        return;
    }
    xQueueReset(timestamps);
    received_time = false;
    find_ack = false;
    stop_requested = false;
    running = true;
    ESP_LOGD(TAG, "Session kind %u starting: free internal=%u largest=%u", kind,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    if (kind == SESSION_PERIODIC) {
        ESP_LOGI(TAG, "Starting %u ms periodic BLE window, mode %d (display %s)",
                 (unsigned)PERIODIC_WINDOW_MS, CHRONVS_PHONE_LINK_MODE,
                 chronvs_system_ui_display_is_off() ? "off" : "on");
    }
    if (xTaskCreate(session_task, "phone_session", 4096, (void *)(uintptr_t)kind, 4, NULL) != pdPASS) {
        running = false;
        status = CHRONVS_PHONE_ERROR;
    }
}

bool chronvs_c3_phone_time_active(void) { return requested || running || commands_waiting(); }
chronvs_phone_time_status_t chronvs_c3_phone_time_status(void) {
    if (requested) return CHRONVS_PHONE_WAITING;
    return window_manual ? status : CHRONVS_PHONE_IDLE;
}
