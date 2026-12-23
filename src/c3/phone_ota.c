#include "c3/phone_ota.h"

#include <stdatomic.h>
#include <stdio.h>

#include "c3/phone_log.h"
#include "c3/phone_photo_protocol.h"
#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"

static const char *TAG = "chronvs_ota";
/* An image that never reaches the fork again is rolled back. A build with
 * -DCHRONVS_OTA_ROLLBACK_TEST never confirms itself and gives up after 60 s,
 * to test the rollback (docs/ota.md). */
#ifdef CHRONVS_OTA_ROLLBACK_TEST
static const int64_t ROLLBACK_AFTER_US = 60LL * 1000000;
#else
static const int64_t ROLLBACK_AFTER_US = 10LL * 60 * 1000000;
#endif
/* How long the progress screen shows a failed update. */
static const int64_t FAILURE_SHOWN_US = 4000000;
/* After "ok": time for the reply, then up to 3 s more for the log lines. */
static const int64_t RESTART_DELAY_US = 1500000, LOG_FLUSH_US = 3000000;

/* NimBLE task state. */
static esp_ota_handle_t handle;
static const esp_partition_t *target;
static uint32_t size, next;
static chronvs_base64_t base64;
static atomic_bool active;

/* Replies, written by the NimBLE task and sent by the session task. */
static _Atomic uint32_t ack_bytes;
static atomic_bool ack_pending, ok_pending;
static const char *_Atomic error_reason;
/* For the progress screen (c3/ota_ui.c): announced size and last failure. */
static _Atomic uint32_t total_bytes;
static _Atomic int64_t failed_at_us;

/* "Procurar atualização": state and when it changed. The phone answers
 * "checking" at once; looking up and downloading takes up to about 40 s. */
static const int64_t CHECK_CONNECT_US = 60000000, CHECK_ANSWER_US = 15000000, CHECK_RESULT_US = 90000000;
static _Atomic int check_state;
static _Atomic int64_t check_since_us;

static void check_set(chronvs_phone_ota_check_t state) {
    atomic_store(&check_since_us, esp_timer_get_time());
    atomic_store(&check_state, state);
}

/* Main task. */
static atomic_bool pending_verify, confirm_requested;
static _Atomic int64_t restart_at_us;

static void fail(const char *reason) {
    if (atomic_exchange(&active, false)) esp_ota_abort(handle);
    ESP_LOGW(TAG, "Update stopped: %s", reason);
    atomic_store(&error_reason, reason);
    atomic_store(&failed_at_us, esp_timer_get_time());
}

static void start(int32_t bytes) {
    if (atomic_exchange(&active, false)) esp_ota_abort(handle);
    target = esp_ota_get_next_update_partition(NULL);
    if (!target) { fail("no update slot"); return; }
    if ((uint32_t)bytes > target->size) { fail("image too large"); return; }
    /* Sequential writes erase sector by sector instead of the whole slot. */
    const esp_err_t result = esp_ota_begin(target, OTA_WITH_SEQUENTIAL_WRITES, &handle);
    if (result != ESP_OK) {
        ESP_LOGW(TAG, "esp_ota_begin: %s", esp_err_to_name(result));
        fail("could not start");
        return;
    }
    size = (uint32_t)bytes;
    next = 0;
    atomic_store(&total_bytes, size);
    atomic_store(&failed_at_us, 0);
    base64 = (chronvs_base64_t){0};
    atomic_store(&error_reason, NULL);
    atomic_store(&active, true);
    atomic_store(&ack_bytes, 0);
    atomic_store(&ack_pending, true);
    ESP_LOGI(TAG, "Update started: %lu bytes into %s", (unsigned long)size, target->label);
}

static void chunk(const chronvs_ota_line_t *line) {
    if (!atomic_load(&active)) return;
    if ((uint32_t)line->offset != next) { fail("chunk out of order"); return; }
    const char *cursor = line->data;
    uint8_t buffer[192];
    while (cursor < line->data_end) {
        const int bytes = chronvs_base64_decode(&base64, &cursor, line->data_end, buffer, sizeof(buffer));
        if (bytes < 0) { fail("invalid Base64"); return; }
        if (!bytes) break;
        if (next + (uint32_t)bytes > size) { fail("more data than announced"); return; }
        if (esp_ota_write(handle, buffer, (size_t)bytes) != ESP_OK) { fail("flash write failed"); return; }
        next += (uint32_t)bytes;
    }
    atomic_store(&ack_bytes, next);
    atomic_store(&ack_pending, true);
}

static void finish(void) {
    if (!atomic_load(&active)) return;
    if (next != size) { fail("image incomplete"); return; }
    atomic_store(&active, false);
    esp_err_t result = esp_ota_end(handle); /* Checks the image and its SHA-256. */
    if (result != ESP_OK) {
        ESP_LOGW(TAG, "esp_ota_end: %s", esp_err_to_name(result));
        atomic_store(&error_reason, "image not valid");
        atomic_store(&failed_at_us, esp_timer_get_time());
        return;
    }
    result = esp_ota_set_boot_partition(target);
    if (result != ESP_OK) {
        ESP_LOGW(TAG, "esp_ota_set_boot_partition: %s", esp_err_to_name(result));
        atomic_store(&error_reason, "could not select the new image");
        atomic_store(&failed_at_us, esp_timer_get_time());
        return;
    }
    ESP_LOGI(TAG, "Update verified: %lu bytes in %s, restarting", (unsigned long)size, target->label);
    atomic_store(&ok_pending, true);
}

void chronvs_phone_ota_receive(chronvs_ota_line_kind_t kind, const chronvs_ota_line_t *line) {
    switch (kind) {
        case CHRONVS_OTA_LINE_START: start(line->size); break;
        case CHRONVS_OTA_LINE_CHUNK: chunk(line); break;
        case CHRONVS_OTA_LINE_END: finish(); break;
        case CHRONVS_OTA_LINE_ABORT:
            if (atomic_load(&active)) fail("cancelled by the phone");
            break;
        case CHRONVS_OTA_LINE_STATE: {
            const int state = atomic_load(&check_state);
            if (state < CHRONVS_OTA_CHECK_CONNECTING || state > CHRONVS_OTA_CHECK_CHECKING) break;
            static const chronvs_phone_ota_check_t states[] = {
                [CHRONVS_OTA_ANSWER_CHECKING] = CHRONVS_OTA_CHECK_CHECKING,
                [CHRONVS_OTA_ANSWER_LATEST] = CHRONVS_OTA_CHECK_LATEST,
                [CHRONVS_OTA_ANSWER_ROLLED] = CHRONVS_OTA_CHECK_ROLLED,
                [CHRONVS_OTA_ANSWER_OFFLINE] = CHRONVS_OTA_CHECK_OFFLINE,
                [CHRONVS_OTA_ANSWER_FAILED] = CHRONVS_OTA_CHECK_FAILED,
                [CHRONVS_OTA_ANSWER_SENDING] = CHRONVS_OTA_CHECK_SENDING,
            };
            check_set(states[line->answer]);
            ESP_LOGI(TAG, "Update check: phone answered %d", (int)line->answer);
            break;
        }
        case CHRONVS_OTA_LINE_NONE: break;
    }
}

void chronvs_phone_ota_check_start(void) {
    const int state = atomic_load(&check_state);
    if (state >= CHRONVS_OTA_CHECK_CONNECTING && state <= CHRONVS_OTA_CHECK_CHECKING) return;
    check_set(CHRONVS_OTA_CHECK_CONNECTING);
}

void chronvs_phone_ota_check_cancel(void) { check_set(CHRONVS_OTA_CHECK_IDLE); }

chronvs_phone_ota_check_t chronvs_phone_ota_check_state(void) {
    const int state = atomic_load(&check_state);
    const int64_t waited = esp_timer_get_time() - atomic_load(&check_since_us);
    const bool late = (state == CHRONVS_OTA_CHECK_CONNECTING && waited > CHECK_CONNECT_US) ||
        (state == CHRONVS_OTA_CHECK_ASKED && waited > CHECK_ANSWER_US) ||
        (state == CHRONVS_OTA_CHECK_CHECKING && waited > CHECK_RESULT_US);
    int expected = state;
    if (late && atomic_compare_exchange_strong(&check_state, &expected, CHRONVS_OTA_CHECK_NO_ANSWER)) {
        ESP_LOGW(TAG, "Update check: no answer (state %d)", state);
        return CHRONVS_OTA_CHECK_NO_ANSWER;
    }
    return (chronvs_phone_ota_check_t)state;
}

bool chronvs_phone_ota_check_waiting(void) {
    const chronvs_phone_ota_check_t state = chronvs_phone_ota_check_state();
    /* SENDING: the phone is downloading; the update keeps the link after it starts. */
    return (state >= CHRONVS_OTA_CHECK_CONNECTING && state <= CHRONVS_OTA_CHECK_CHECKING) ||
        (state == CHRONVS_OTA_CHECK_SENDING &&
         esp_timer_get_time() - atomic_load(&check_since_us) < CHECK_ANSWER_US);
}

void chronvs_phone_ota_send_check(uint16_t connection, bool (*write)(uint16_t connection, const char *line)) {
    int expected = CHRONVS_OTA_CHECK_CONNECTING;
    if (atomic_load(&check_state) != expected || !write(connection, CHRONVS_OTA_CHECK_LINE)) return;
    if (atomic_compare_exchange_strong(&check_state, &expected, CHRONVS_OTA_CHECK_ASKED)) {
        atomic_store(&check_since_us, esp_timer_get_time());
        ESP_LOGI(TAG, "Update check: asked the phone");
    }
}

void chronvs_phone_ota_link_lost(void) {
    if (atomic_load(&active)) fail("Bluetooth link lost");
    atomic_store(&ack_pending, false);
    atomic_store(&error_reason, NULL);
}

bool chronvs_phone_ota_active(void) { return atomic_load(&active) || atomic_load(&ok_pending); }

void chronvs_phone_ota_progress(chronvs_phone_ota_progress_t *out) {
    out->done = atomic_load(&ack_bytes);
    out->total = atomic_load(&total_bytes);
    const int64_t failed_at = atomic_load(&failed_at_us);
    if (atomic_load(&ok_pending)) out->stage = CHRONVS_OTA_STAGE_RESTARTING;
    else if (atomic_load(&active)) out->stage = CHRONVS_OTA_STAGE_RECEIVING;
    else if (failed_at && esp_timer_get_time() - failed_at < FAILURE_SHOWN_US) out->stage = CHRONVS_OTA_STAGE_FAILED;
    else out->stage = CHRONVS_OTA_STAGE_IDLE;
}

void chronvs_phone_ota_confirm(void) {
#ifndef CHRONVS_OTA_ROLLBACK_TEST
    atomic_store(&confirm_requested, true);
#endif
}

void chronvs_phone_ota_send(uint16_t connection, chronvs_phone_ota_write_t write) {
    char line[96];
    const char *reason = atomic_load(&error_reason);
    if (reason) {
        if (chronvs_phone_ota_error_text(line, sizeof(line), reason) && write(connection, line))
            atomic_compare_exchange_strong(&error_reason, &reason, NULL);
        return;
    }
    if (atomic_load(&ack_pending)) {
        atomic_store(&ack_pending, false);
        if (chronvs_phone_ota_ack_text(line, sizeof(line), atomic_load(&ack_bytes)) && !write(connection, line))
            atomic_store(&ack_pending, true);
    }
    if (atomic_load(&ok_pending) && !atomic_load(&restart_at_us) &&
        write(connection, "{\"t\":\"chronvs-ota\",\"ok\":1}\r\n"))
        atomic_store(&restart_at_us, esp_timer_get_time() + RESTART_DELAY_US);
}

void chronvs_phone_ota_about(chronvs_phone_ota_about_t *out) {
    const esp_app_desc_t *app = esp_app_get_description();
    const esp_partition_t *running = esp_ota_get_running_partition();
    *out = (chronvs_phone_ota_about_t){app->version, app->date, app->time, running ? running->label : "?"};
}

size_t chronvs_phone_ota_version_text(char *out, size_t capacity) {
    const esp_app_desc_t *app = esp_app_get_description();
    const esp_partition_t *running = esp_ota_get_running_partition();
    /* version: git describe of the build (the release tag, as v1.2.3, in CI). */
    const int length = snprintf(out, capacity,
                                "{\"t\":\"chronvs-ver\",\"v\":\"%s\",\"fw\":\"%s %s\",\"part\":\"%s\"}\r\n",
                                app->version, app->date, app->time, running ? running->label : "?");
    return length > 0 && (size_t)length < capacity ? (size_t)length : 0;
}

void chronvs_phone_ota_boot_check(void) {
    const esp_app_desc_t *app = esp_app_get_description();
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t state = ESP_OTA_IMG_UNDEFINED;
    const bool known = running && esp_ota_get_state_partition(running, &state) == ESP_OK;
    pending_verify = known && state == ESP_OTA_IMG_PENDING_VERIFY;
    ESP_LOGI(TAG, "Firmware %s (%s %s) in %s%s; reset reason %d", app->version, app->date, app->time,
             running ? running->label : "?", pending_verify ? ", waiting for confirmation" : "",
             (int)esp_reset_reason());
}

bool chronvs_phone_ota_unconfirmed(void) { return atomic_load(&pending_verify); }

void chronvs_phone_ota_poll(void) {
    const int64_t restart_at = atomic_load(&restart_at_us);
    const int64_t now = esp_timer_get_time();
    if (restart_at && now >= restart_at && (!chronvs_phone_log_pending() || now >= restart_at + LOG_FLUSH_US))
        esp_restart();
    if (!atomic_load(&pending_verify)) return;
    if (atomic_load(&confirm_requested)) {
        const esp_err_t result = esp_ota_mark_app_valid_cancel_rollback();
        ESP_LOGI(TAG, "Firmware confirmed: %s", esp_err_to_name(result));
        atomic_store(&pending_verify, false);
    } else if (esp_timer_get_time() >= ROLLBACK_AFTER_US) {
        ESP_LOGW(TAG, "Firmware not confirmed by Gadgetbridge: rolling back");
        esp_ota_mark_app_invalid_rollback_and_reboot();
    }
}
