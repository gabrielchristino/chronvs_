/* Bluetooth LE session with Gadgetbridge: NimBLE advertising, the Nordic
 * UART service, the line reader and the window scheduler (15 s every 3 min,
 * longer while a phone screen, a call or a queued message needs the link).
 * Each received GB({...}) line is dispatched to notifications, pictures or
 * features; the main task applies them in chronvs_c3_phone_time_poll().
 * Measurements and Android setup: docs/esp32-2424s012c.md. */
#include "c3/phone_time.h"
#include <time.h>
#include "c3/sleep_plan.h"
#include "esp_sleep.h"
#include "esp_attr.h"
#include "c3/board.h"
#include "apps/watch_app.h"
#include "services/phone_calendar.h"
#include "c3/sleep_schedule.h"
#include "services/watch_face.h"

#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "c3/phone_call.h"
#include "c3/phone_features.h"
#include "c3/phone_log.h"
#include "c3/phone_log_protocol.h"
#include "c3/phone_notification_protocol.h"
#include "c3/phone_ota.h"
#include "c3/phone_outbox.h"
#include "c3/phone_sync.h"
#include "c3/phone_photo.h"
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
#include "ui/system_ui.h"

static const char *TAG = "chronvs_phone";
/* Advertised name: the Gadgetbridge Chronvs fork claims "Tempus" (and the
 * older "Bangle.js Chronvs"); stock Gadgetbridge no longer recognizes it. */
static const char name[] = "Tempus";
static const ble_uuid128_t uart_service = BLE_UUID128_INIT(
    0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0, 0x93, 0xf3, 0xa3, 0xb5, 0x01, 0x00, 0x40, 0x6e);
static const ble_uuid128_t uart_receive = BLE_UUID128_INIT(
    0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0, 0x93, 0xf3, 0xa3, 0xb5, 0x02, 0x00, 0x40, 0x6e);
static const ble_uuid128_t uart_notify = BLE_UUID128_INIT(
    0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0, 0x93, 0xf3, 0xa3, 0xb5, 0x03, 0x00, 0x40, 0x6e);

static QueueHandle_t timestamps;
static chronvs_phone_rx_t receiver;
static _Atomic chronvs_phone_time_status_t status;
static atomic_bool running, stop_requested, keep_link;
static atomic_int connection_handle = BLE_HS_CONN_HANDLE_NONE;
static atomic_bool subscribed, find_ack;
/* The Gadgetbridge Chronvs fork asked for the log on this connection. */
static atomic_bool log_wanted;
/* The fork said hello: send the build once (chronvs-ver). */
static atomic_bool version_pending;
/* The fork said hello on this connection: it understands chronvs-ota. */
static atomic_bool fork_connected;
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
/* Keep mode yields to the other link modes and the sleep schedule, which close the link to
 * deep-sleep: the window then ends like a normal one. */
static atomic_bool hold_allowed = true;
/* Display off: a window that is not held ends once the phone has been silent
 * for QUIET_US, instead of keeping the radio on for the full 15 s. */
static atomic_bool display_off;
/* PERIODIC by day: also ends after CHRONVS_LINK_SEEK_MS without the phone. */
static atomic_bool short_seek;
/* The last session is over but not yet accounted for by the poll. */
static bool was_running;
static _Atomic int64_t traffic_us;
enum { WINDOW_MIN_READY_US = 6000000, QUIET_US = 4000000 };
/* Turns of the session loop; each one wakes the processor from light sleep. */
enum { TURN_UPDATE_MS = 10, TURN_MS = 100, TURN_IDLE_MS = 500 };

void chronvs_c3_phone_link_allow_hold(bool allow) { hold_allowed = allow; }
/* Window statistics for the serial log (session task writes, BLE task stamps). */
static int64_t window_started_us;
static _Atomic int64_t connected_us, subscribed_at_us;
static unsigned windows_total, windows_connected;
static int64_t connect_delay_total_ms;
#ifndef CHRONVS_PHONE_PERIOD_MS
/* 3 min since 19/12/2026 (was 5 min); chosen by the user after bench tests. */
#define CHRONVS_PHONE_PERIOD_MS 180000
#endif
/* Kept across deep sleep: windows in a row that did not find the phone, when
 * the calendar was last asked for and when the first of those windows ended
 * (system clock, 0 never; set or not, it runs through deep sleep). */
#define LINK_STATE_MAGIC 0x4C4E4B32u /* "LNK2" */
static RTC_NOINIT_ATTR struct { uint32_t magic, misses, calendar, away_since; } link_state;
enum { CALENDAR_SYNC_S = 6 * 3600 };

static int64_t away_seconds(void) {
    if (link_state.magic != LINK_STATE_MAGIC || !link_state.away_since) return 0;
    const int64_t away = (int64_t)time(NULL) - link_state.away_since;
    return away > 0 ? away : 0;
}

chronvs_link_mode_t chronvs_c3_phone_link_mode(void) {
    return chronvs_sleep_link_effective(chronvs_link_mode(), away_seconds());
}

/* A session that ended without the phone starts its absence; a ready link
 * ends it. A link closed on purpose (the night) is no absence. */
static void track_absence(bool session_ended) {
    if (chronvs_c3_phone_connected() || (session_ended && subscribed_at_us)) {
        if (link_state.away_since)
            ESP_LOGI(TAG, "Phone back after %lld s away", (long long)away_seconds());
        link_state.away_since = 0;
    } else if (session_ended && !link_state.away_since) {
        const time_t now = time(NULL);
        link_state.away_since = now > 0 ? (uint32_t)now : 1;
    }
}

/* The period in use: 2 min in the PERIODIC link mode (Ajustes > Conexao),
 * 5 min while the phone is away, an hour once ALWAYS gave up on it. */
static int64_t period_us(void) {
    if (chronvs_sleep_link_hibernates(chronvs_link_mode(), away_seconds()))
        return CHRONVS_LINK_HIBERNATE_PERIOD_S * 1000000LL;
    if (chronvs_c3_phone_link_mode() == CHRONVS_LINK_PERIODIC)
        return chronvs_sleep_link_period(link_state.misses) * 1000000LL;
    return CHRONVS_PHONE_PERIOD_MS * 1000LL;
}

/* Lighting the display connects: always in SCREEN, night included,
 * and by day in PERIODIC. The PERIODIC night keeps its hourly plan. */
static bool display_connects(chronvs_link_mode_t mode) {
    return mode == CHRONVS_LINK_SCREEN || (mode == CHRONVS_LINK_PERIODIC && !chronvs_sleep_night());
}

/* The window schedule in wall-clock seconds, in RTC memory: a deep-sleep
 * wake (PERIODIC, a touch at night) restarts the firmware, and without it every
 * touch would push the next window three minutes away. */
#define SCHEDULE_MAGIC 0x57494E31u /* "WIN1" */
static RTC_NOINIT_ATTR struct { uint32_t magic, last, next; } schedule;

static void schedule_next(int64_t now_us, int64_t at_us) {
    const time_t wall = time(NULL);
    if (!chronvs_c3_time_valid()) return;
    schedule.next = (uint32_t)(wall + (at_us - now_us) / 1000000LL);
    schedule.magic = SCHEDULE_MAGIC;
}

static void schedule_opened(void) {
    if (!chronvs_c3_time_valid()) return;
    schedule.last = (uint32_t)time(NULL);
    schedule.next = schedule.last + (uint32_t)(period_us() / 1000000);
    schedule.magic = SCHEDULE_MAGIC;
}

int32_t chronvs_c3_phone_time_seconds_to_window(void) {
    if (!next_window_us) return (int32_t)(period_us() / 1000000);
    const int64_t left = (next_window_us - esp_timer_get_time()) / 1000000LL;
    return left < 0 ? 0 : (int32_t)left;
}
/* Internal heap needed before starting NimBLE (see chronvs_c3_phone_time_poll). */
enum { BLE_MIN_FREE_BYTES = 46000, BLE_MIN_BLOCK_BYTES = 20000 };
static int64_t memory_retry_us;
static int64_t next_calendar_sync_us; /* 0: at the first ready connection. */
enum { SESSION_PERIODIC, SESSION_MANUAL, SESSION_CONTROLS, SESSION_COMMAND };

static void handle_line(const char *line) {
    ESP_LOGD(TAG, "RX %u bytes: %.56s", (unsigned)strlen(line), line);
    int64_t seconds;
    if (!received_time && chronvs_phone_parse_time(line, &seconds)) {
        xQueueOverwrite(timestamps, &seconds);
        received_time = true;
        return;
    }
    chronvs_phone_hello_t hello;
    if (chronvs_phone_hello_parse(line, &hello)) {
        log_wanted = hello.log;
        version_pending = true;
        fork_connected = true;
        chronvs_phone_ota_confirm();
        chronvs_phone_sync_connected();
        ESP_LOGI(TAG, "Gadgetbridge Chronvs v%ld connected (log %s)", (long)hello.version,
                 hello.log ? "on" : "off");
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
    chronvs_ota_line_t update;
    const chronvs_ota_line_kind_t update_kind = chronvs_phone_ota_parse(line, &update);
    if (update_kind != CHRONVS_OTA_LINE_NONE) {
        chronvs_phone_ota_receive(update_kind, &update);
        return;
    }
    chronvs_phone_photo_line_t photo;
    const chronvs_photo_line_kind_t photo_kind = chronvs_phone_photo_parse(line, &photo);
    if (photo_kind != CHRONVS_PHOTO_LINE_NONE) {
        chronvs_phone_photo_receive(photo_kind, &photo);
        return;
    }
    if (chronvs_phone_sync_receive(line)) return;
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
    traffic_us = esp_timer_get_time();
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
    ESP_LOGD(TAG, "Advertising as %s", name);
}

static int gap_event(struct ble_gap_event *event, void *arg) {
    (void)arg;
    if (stop_requested) return 0;
    if (event->type == BLE_GAP_EVENT_CONNECT && event->connect.status == 0) {
        connection_handle = event->connect.conn_handle;
        log_wanted = false;
        version_pending = false;
        fork_connected = false;
        receiver.length = 0;
        receiver.overflow = false;
        if (status != CHRONVS_PHONE_SYNCED) status = CHRONVS_PHONE_CONNECTED;
        const int64_t now = esp_timer_get_time();
        if (!connected_us) connected_us = now;
        ESP_LOGD(TAG, "Bluetooth peer connected after %lld ms", (now - window_started_us) / 1000);
    } else if (event->type == BLE_GAP_EVENT_SUBSCRIBE && event->subscribe.attr_handle == notify_handle) {
        subscribed = event->subscribe.cur_notify;
        if (subscribed && !subscribed_at_us) subscribed_at_us = esp_timer_get_time();
        ESP_LOGD(TAG, "UART notify %s after %lld ms", subscribed ? "on" : "off",
                 (esp_timer_get_time() - window_started_us) / 1000);
    } else if (event->type == BLE_GAP_EVENT_CONN_UPDATE) {
        struct ble_gap_conn_desc desc;
        if (!ble_gap_conn_find(event->conn_update.conn_handle, &desc)) {
#define LINK_FORMAT "Link parameters: status=%d interval=%u.%02u ms latency=%u timeout=%u ms"
#define LINK_ARGS event->conn_update.status, desc.conn_itvl * 125 / 100, desc.conn_itvl * 125 % 100, \
                  desc.conn_latency, desc.supervision_timeout * 10
            if (KEEP_LINK_MODE) ESP_LOGI(TAG, LINK_FORMAT, LINK_ARGS); /* Rare in keep mode. */
            else ESP_LOGD(TAG, LINK_FORMAT, LINK_ARGS);
        }
    } else if (event->type == BLE_GAP_EVENT_CONNECT || event->type == BLE_GAP_EVENT_DISCONNECT) {
        if (event->type == BLE_GAP_EVENT_DISCONNECT)
            ESP_LOGI(TAG, "Bluetooth peer disconnected: reason=0x%03x after %lld ms",
                     event->disconnect.reason, (esp_timer_get_time() - window_started_us) / 1000);
        else ESP_LOGI(TAG, "Bluetooth connection failed: status=%d", event->connect.status);
        subscribed = false;
        fork_connected = false;
        connection_handle = BLE_HS_CONN_HANDLE_NONE;
        chronvs_phone_ota_link_lost();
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

/* Writes one line in MTU-sized notifications. False only when nothing was
 * sent, so the caller can retry the whole line. Once part of it is out, a
 * full buffer (a burst such as a screenshot) is waited for: resending from
 * the start would hand the phone the beginning twice (malformed JSON). */
static bool send_line(uint16_t connection, const char *line) {
    const size_t mtu = ble_att_mtu(connection);
    if (mtu < 23) return false;
    bool started = false;
    unsigned waits = 0;
    for (size_t remaining = strlen(line); remaining;) {
        const size_t chunk = remaining < mtu - 3 ? remaining : mtu - 3;
        struct os_mbuf *packet = ble_hs_mbuf_from_flat(line, chunk);
        if (!packet || ble_gatts_notify_custom(connection, notify_handle, packet) != 0) {
            /* Up to 3 s: then the link is gone and the line is lost anyway. */
            if (!started || ++waits > 150 || connection_handle != connection) return started;
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }
        started = true;
        traffic_us = esp_timer_get_time();
        line += chunk;
        remaining -= chunk;
    }
    return true;
}

static void send_pending(uint16_t connection, bool *request_weather) {
    /* Update replies pace the phone's transfer: they go first. */
    chronvs_phone_ota_send(connection, send_line);
    if (atomic_load(&version_pending)) {
        char version[176];
        if (chronvs_phone_ota_version_text(version, sizeof(version)) && send_line(connection, version))
            version_pending = false;
    }
    /* The fork checks against the version it was just told. */
    if (atomic_load(&fork_connected) && !atomic_load(&version_pending))
        chronvs_phone_ota_send_check(connection, send_line);
    /* Commands, replies and SMS first; a refused line waits for the next turn. */
    if (!chronvs_phone_outbox_send(connection, send_line)) return;
    if (atomic_load(&fork_connected) && !chronvs_phone_sync_send(connection, send_line)) return;
    if (atomic_exchange(&find_ack, false)) {
        int8_t rssi;
        char message[100];
        if (!ble_gap_conn_rssi(connection, &rssi))
            snprintf(message, sizeof(message),
                "{\"t\":\"info\",\"msg\":\"Tempus ao alcance (%d dBm)\"}\r\n", (int)rssi);
        else snprintf(message, sizeof(message), "{\"t\":\"info\",\"msg\":\"Tempus ao alcance\"}\r\n");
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
            next_calendar_sync_us = now + CALENDAR_SYNC_S * 1000000LL;
            link_state.calendar = (uint32_t)time(NULL);
            ESP_LOGI(TAG, "Calendar sync requested with %u event(s) on the watch", count);
        }
    }
    /* Log last, one line per turn, so it never delays commands. */
    if (log_wanted) chronvs_phone_log_send(connection, send_line);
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
        int64_t subscribed_us = 0, weather_requested_us = 0, link_retry_us = 0;
        bool request_weather = true, slow_link_requested = false;
        while (!stop_requested && status != CHRONVS_PHONE_ERROR) {
            const uint16_t connection = connection_handle;
            const int64_t now = esp_timer_get_time();
            const bool ready = subscribed && connection != BLE_HS_CONN_HANDLE_NONE;
            const bool keep = KEEP_LINK_MODE && kind != SESSION_MANUAL && hold_allowed;
            const bool foreground = keep_link;
            /* Keep mode re-advertises for one window after losing the link. */
            if (keep && ready) expiry = now + (int64_t)PERIODIC_WINDOW_MS * 1000;
            if (now >= expiry && !(foreground && ready)) break;
            if (short_seek && display_off && !keep && !foreground && kind == SESSION_PERIODIC && !connected_us &&
                now - window_started_us >= CHRONVS_LINK_SEEK_MS * 1000LL)
                break;
            /* An app opened the link: in keep mode it stays held after the app
             * closes (23/12/2026: it dropped and waited for the next window). */
            if (kind == SESSION_CONTROLS && !foreground && !keep && !chronvs_phone_outbox_waiting()) break;
            if (ready) {
                if (!subscribed_us) subscribed_us = now;
                if (display_off && !keep && !foreground && kind != SESSION_MANUAL &&
                    now - subscribed_us >= WINDOW_MIN_READY_US && now - traffic_us >= QUIET_US &&
                    !chronvs_phone_outbox_waiting() && !chronvs_phone_photo_receiving())
                    break;
                /* Android subscribes before its initialization transaction ends. */
                if (now - subscribed_us >= 1500000) {
                    if (request_weather) weather_requested_us = now;
                    send_pending(connection, &request_weather);
                }
                /* An update moves 1.3 MB in acknowledged chunks, a picture 24 KiB:
                 * at the slow interval they take many minutes, or half a minute.
                 * Ask for the fast link now; the slow one returns once they end.
                 * NimBLE refuses a request while the previous one is under way
                 * (Android took 13 s on 24/12/2026, longer than the picture):
                 * a refused one is repeated every second, or the link would
                 * stay fast, and the radio awake, until it dropped. */
                const bool bulk = chronvs_phone_ota_active() || chronvs_phone_photo_receiving();
                if (keep && slow_link_requested && bulk && now >= link_retry_us) {
                    const struct ble_gap_upd_params fast = {
                        .itvl_min = 12, .itvl_max = 24, .latency = 0,
                        .supervision_timeout = 500, .min_ce_len = 0, .max_ce_len = 0,
                    };
                    const int result = ble_gap_update_params(connection, &fast);
                    ESP_LOGI(TAG, "Fast link for the %s: %d", chronvs_phone_ota_active() ? "update" : "picture",
                             result);
                    if (result == 0) slow_link_requested = false;
                    else link_retry_us = now + 1000000;
                }
                if (keep && !slow_link_requested && !bulk && now - subscribed_us >= 5000000 &&
                    now >= link_retry_us) {
                    /* 0.75-1 s interval, two skipped events, 10 s supervision. */
                    const struct ble_gap_upd_params slow = {
                        .itvl_min = 600, .itvl_max = 800, .latency = 2,
                        .supervision_timeout = 1000, .min_ce_len = 0, .max_ce_len = 0,
                    };
                    const int result = ble_gap_update_params(connection, &slow);
                    ESP_LOGD(TAG, "Slow link requested: %d", result);
                    if (result == 0) slow_link_requested = true;
                    else link_retry_us = now + 1000000;
                }
                if (keep && weather_requested_us && now - weather_requested_us >= 1800000000LL)
                    request_weather = true;
            } else {
                subscribed_us = 0;
                request_weather = true;
                slow_link_requested = false;
                link_retry_us = 0;
            }
            /* Acknowledge update chunks promptly; otherwise poll slowly, and
             * slower still on a held link with the display off and nothing
             * moving. The phone's messages do not wait for this loop: they
             * arrive in the NimBLE task. */
            const bool idle = ready && keep && display_off && !foreground && slow_link_requested &&
                now - traffic_us >= QUIET_US && !chronvs_phone_outbox_waiting() &&
                !chronvs_phone_photo_receiving();
            vTaskDelay(pdMS_TO_TICKS(chronvs_phone_ota_active() ? TURN_UPDATE_MS : idle ? TURN_IDLE_MS : TURN_MS));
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

bool chronvs_c3_phone_connected(void) { return subscribed && !stop_requested; }

void chronvs_c3_phone_sync_stop(void) {
    requested = false;
    controls_visible = false;
    keep_link = false;
    was_running = false; /* The poll that clears it stops during the shutdown. */
    stop_requested = true;
    status = CHRONVS_PHONE_IDLE;
    if (timestamps) xQueueReset(timestamps);
    chronvs_phone_outbox_clear();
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
                                      "Calendario", "Relogio", "weather", "sms",
                                      "navigation"};
    const char *active = chronvs_app_active_id();
    if (!active) return false;
    for (unsigned i = 0; i < sizeof(ids) / sizeof(ids[0]); ++i)
        if (!strcmp(active, ids[i])) return true;
    return false;
}

/* The Bluetooth window after a timer wake in the night or in the SCREEN link
 * mode (sleep_plan.h), where no periodic window opens with the display off. */
static bool wake_window;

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
    static uint32_t face_revision, photo_revision, calendar_revision;
    chronvs_watch_face_poll();
    /* A new face, a newly decoded photo or a calendar change it may show. */
    if (face_revision != chronvs_watch_face_revision() || photo_revision != chronvs_phone_photo_revision() ||
        calendar_revision != chronvs_phone_calendar_revision()) {
        face_revision = chronvs_watch_face_revision();
        photo_revision = chronvs_phone_photo_revision();
        calendar_revision = chronvs_phone_calendar_revision();
        chronvs_watch_app_refresh();
    }
    chronvs_phone_sync_poll();
    /* A call keeps the link so the watch can answer, reject or end it. Apps
     * that show or send phone data keep it while on screen with the display on. */
    const bool foreground = ((controls_visible || phone_app_visible()) &&
                             !chronvs_system_ui_display_is_off()) ||
        chronvs_c3_phone_call_active() || chronvs_phone_ota_active() || chronvs_phone_ota_check_waiting();
    if (foreground && !keep_link) next_live_attempt_us = now;
    keep_link = foreground;
    /* Without a valid time (after a power loss) the first window opens
     * right after boot: the phone is the only clock source. */
    if (!next_window_us) {
        const bool clock_valid = chronvs_c3_time_valid();
        const esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
        const bool slept = cause == ESP_SLEEP_WAKEUP_TIMER || cause == ESP_SLEEP_WAKEUP_GPIO;
        if (!slept || link_state.magic != LINK_STATE_MAGIC) {
            memset(&link_state, 0, sizeof(link_state));
            link_state.magic = LINK_STATE_MAGIC;
        }
        const chronvs_link_mode_t mode = chronvs_c3_phone_link_mode();
        const unsigned misses = link_state.misses;
        if (cause == ESP_SLEEP_WAKEUP_GPIO) link_state.misses = 0; /* A touch: look for the phone again. */
        /* Not at every wake: the 6 h count from the last request. */
        const int64_t since_calendar = (int64_t)time(NULL) - link_state.calendar;
        if (clock_valid && link_state.calendar && since_calendar >= 0 && since_calendar < CALENDAR_SYNC_S)
            next_calendar_sync_us = now + (CALENDAR_SYNC_S - since_calendar) * 1000000LL;
        if (!clock_valid || chronvs_phone_ota_unconfirmed() || (mode == CHRONVS_LINK_SCREEN && !slept)) {
            /* A new image waits for the hello that confirms it: no 3 min wait. */
            next_window_us = now + 5000000LL;
        } else if (slept && schedule.magic == SCHEDULE_MAGIC) {
            const int64_t wall = time(NULL);
            const bool night = chronvs_sleep_night(), touch = cause == ESP_SLEEP_WAKEUP_GPIO;
            uint32_t delay = chronvs_sleep_window_delay(
                wall - schedule.last, (int64_t)schedule.next - wall, cause == ESP_SLEEP_WAKEUP_TIMER,
                touch && display_connects(mode));
            /* Every time the display lights; in PERIODIC, at once if the last window failed. */
            if (touch && display_connects(mode) && (mode == CHRONVS_LINK_SCREEN || misses))
                delay = 2;
            next_window_us = now + delay * 1000000LL;
            wake_window = !touch && (night || mode == CHRONVS_LINK_SCREEN);
            ESP_LOGI(TAG, "Woke from deep sleep: Bluetooth window in %u s; %u missed before it", (unsigned)delay, misses);
        } else {
            next_window_us = now + period_us();
        }
        schedule_next(now, next_window_us);
        if (!clock_valid) ESP_LOGI(TAG, "Clock not set: first Bluetooth window in 5 s");
    }
    /* In the modes that sleep between windows the period counts from the end of
     * a session, which may have been held for minutes with the display on; and
     * lighting the display connects, when nothing was running. */
    static bool was_off;
    const bool off = chronvs_system_ui_display_is_off();
    display_off = off;
    if (was_off && !off) link_state.misses = 0;
    const bool active = running; /* The session task clears it at any moment. */
    track_absence(was_running && !active);
    const chronvs_link_mode_t mode = chronvs_c3_phone_link_mode();
    if (display_connects(mode) && !active) {
        if (was_running) {
            if (subscribed_at_us) link_state.misses = 0;
            else if (link_state.misses < 1000) ++link_state.misses;
            next_window_us = now + period_us();
            schedule_opened();
        }
        if (was_off && !off && !wake_window) next_window_us = now;
    }
    was_running = active;
    was_off = off;
    if (active) return;
    const bool queued = chronvs_phone_outbox_discard_expired(now) && now >= next_command_attempt_us;
    bool periodic = now >= next_window_us;
    /* Sleep schedule: no periodic window while the watch waits awake in the
     * night with the display off, except the one after each hourly timer wake
     * (sleep_plan.h), which syncs the clock and the night's notifications
     * (they do not light the display, phone_notification_ui.c) before the
     * watch sleeps again. The SCREEN link mode does the same by day. A new
     * image still needs its window: Gadgetbridge's hello is what confirms it. */
    if (periodic && !wake_window && (chronvs_sleep_night() || mode == CHRONVS_LINK_SCREEN) && off &&
        !chronvs_phone_ota_unconfirmed()) {
        next_window_us = now + period_us();
        schedule_next(now, next_window_us);
        periodic = false;
    }
    if ((!requested && !queued && !periodic && !(foreground && now >= next_live_attempt_us)) ||
        now < memory_retry_us) return;
    /* NimBLE asserts (and resets the watch) when it cannot allocate its
     * mutexes (seen on 19/12/2026 after a Wi-Fi/TLS session). A healthy start had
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
    wake_window = false; /* Only one window per wake. */
    const unsigned kind = requested ? SESSION_MANUAL : periodic ? SESSION_PERIODIC :
        foreground ? SESSION_CONTROLS : SESSION_COMMAND;
    next_window_us = now + period_us();
    schedule_opened();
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
    /* The night's hourly window and a new image's keep the full 15 s. */
    short_seek = mode == CHRONVS_LINK_PERIODIC && !chronvs_sleep_night() && !chronvs_phone_ota_unconfirmed();
    running = true;
    ESP_LOGD(TAG, "Session kind %u starting: free internal=%u largest=%u", kind,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    if (kind == SESSION_PERIODIC) {
        ESP_LOGD(TAG, "Starting %u ms periodic BLE window, mode %d (display %s)",
                 (unsigned)PERIODIC_WINDOW_MS, CHRONVS_PHONE_LINK_MODE,
                 chronvs_system_ui_display_is_off() ? "off" : "on");
    }
    if (xTaskCreate(session_task, "phone_session", 4096, (void *)(uintptr_t)kind, 4, NULL) != pdPASS) {
        running = false;
        status = CHRONVS_PHONE_ERROR;
    }
}

/* The window of a timer wake still to open counts: the watch must not go back
 * to sleep in the 2 s before it (sleep_schedule.c). */
bool chronvs_c3_phone_time_active(void) {
    return requested || running || was_running || wake_window || chronvs_phone_outbox_waiting();
}
chronvs_phone_time_status_t chronvs_c3_phone_time_status(void) {
    if (requested) return CHRONVS_PHONE_WAITING;
    return window_manual ? status : CHRONVS_PHONE_IDLE;
}
