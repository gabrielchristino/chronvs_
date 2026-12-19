#include "c3/time.h"

#include <stdlib.h>
#include <sys/time.h>
#include <time.h>

#include "apps/watch_app.h"
#include "core/calendar.h"
#include "esp_log.h"
#include "esp_netif_sntp.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "services/Relogio_service.h"
#include "services/wifi_session_service.h"

static const char *TAG = "chronvs_c3_time";
static QueueHandle_t sync_results;
static int64_t next_sync_us;
static bool syncing;

static void observe_system_time(void) {
    const time_t now = time(NULL);
    struct tm local;
    if (!localtime_r(&now, &local) || local.tm_year < 100 || local.tm_year >= 200) return;
    const chronvs_time_t sample = {
        .year = local.tm_year - 100, .month = local.tm_mon + 1, .day = local.tm_mday,
        .hour = local.tm_hour, .minute = local.tm_min, .second = local.tm_sec,
        .weekday = local.tm_wday, .valid = true,
    };
    chronvs_Relogio_observe_time(&sample);
    chronvs_watch_app_refresh();
}

bool chronvs_c3_time_set_epoch(int64_t seconds) {
    const struct timeval value = {.tv_sec = seconds};
    if (settimeofday(&value, NULL) != 0) return false;
    observe_system_time();
    return true;
}

bool chronvs_c3_time_set(const chronvs_time_t *sample) {
    if (!chronvs_calendar_valid(2000 + sample->year, sample->month, sample->day) ||
        sample->hour > 23 || sample->minute > 59) return false;
    struct tm local = {
        .tm_year = sample->year + 100, .tm_mon = sample->month - 1, .tm_mday = sample->day,
        .tm_hour = sample->hour, .tm_min = sample->minute, .tm_isdst = -1,
    };
    time_t seconds = mktime(&local);
    return seconds != (time_t)-1 && chronvs_c3_time_set_epoch(seconds);
}

static void synchronize(void *arg) {
    (void)arg;
    esp_err_t result = chronvs_wifi_session_acquire();
    if (result == ESP_OK) {
        esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
        result = esp_netif_sntp_init(&config);
        if (result == ESP_OK) {
            result = esp_netif_sntp_sync_wait(pdMS_TO_TICKS(15000));
            esp_netif_sntp_deinit();
        }
        chronvs_wifi_session_release();
    }
    ESP_LOGI(TAG, "NTP: %s", esp_err_to_name(result));
    xQueueOverwrite(sync_results, &result);
    vTaskDelete(NULL);
}

void chronvs_c3_time_init(void) {
    setenv("TZ", "BRT3", 1);
    tzset();
    observe_system_time();
    if (chronvs_wifi_session_configured() && chronvs_wifi_session_init())
        sync_results = xQueueCreate(1, sizeof(esp_err_t));
}

void chronvs_c3_time_poll(void) {
    if (!sync_results) return;
    esp_err_t result;
    const int64_t now = esp_timer_get_time();
    if (xQueueReceive(sync_results, &result, 0) == pdTRUE) {
        syncing = false;
        if (result == ESP_OK) observe_system_time();
        next_sync_us = now + (result == ESP_OK ? 43200000000LL : 300000000LL);
    }
    if (!syncing && now >= next_sync_us) {
        syncing = xTaskCreate(synchronize, "time_sync", 4096, NULL, 4, NULL) == pdPASS;
        if (!syncing) next_sync_us = now + 60000000LL;
    }
}
