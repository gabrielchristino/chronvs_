#include "services/weather_service.h"
#include "services/weather_data.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"


/* Fixed-width record, without bool or implicit snapshot padding. */
typedef struct {
    int64_t updated_epoch;
    float temperature, apparent, minimum, maximum;
    int16_t code;
    uint8_t humidity, version;
    uint32_t reserved;
} weather_record_t;

static SemaphoreHandle_t lock;
static chronvs_weather_snapshot_t cached;
static chronvs_weather_state_t state;
static const char *last_error = "";
static bool initialized, pending;


static void load_cache(void) {
    nvs_handle_t storage;
    if (nvs_open("weather", NVS_READONLY, &storage) != ESP_OK) return;
    weather_record_t record = {0};
    size_t size = sizeof(record);
    esp_err_t err = nvs_get_blob(storage, "snapshot_v1", &record, &size);
    nvs_close(storage);
    if (err != ESP_OK || size != sizeof(record) || record.version != 1 || record.reserved) return;
    chronvs_weather_snapshot_t candidate = {
        .updated_epoch = record.updated_epoch, .temperature_c = record.temperature,
        .apparent_temperature_c = record.apparent, .minimum_c = record.minimum,
        .maximum_c = record.maximum, .weather_code = record.code,
        .humidity_percent = record.humidity, .valid = true,
    };
    if (chronvs_weather_snapshot_valid(&candidate)) cached = candidate;
}

bool chronvs_weather_init(void) {
    if (initialized) return true;
    if (!lock) lock = xSemaphoreCreateMutex();
    if (!lock) return false;
    load_cache();
    initialized = true;
    return true;
}

bool chronvs_weather_get_snapshot(chronvs_weather_snapshot_t *snapshot) {
    if (!snapshot) return false;
    *snapshot = (chronvs_weather_snapshot_t){0};
    if (!initialized) return false;
    xSemaphoreTake(lock, portMAX_DELAY);
    *snapshot = cached;
    xSemaphoreGive(lock);
    return snapshot->valid;
}

chronvs_weather_state_t chronvs_weather_state(void) {
    if (!initialized) return CHRONVS_WEATHER_IDLE;
    xSemaphoreTake(lock, portMAX_DELAY);
    chronvs_weather_state_t value = state;
    xSemaphoreGive(lock);
    return value;
}

bool chronvs_weather_take_result(chronvs_weather_snapshot_t *snapshot, char *error, size_t size) {
    if (!initialized) return false;
    xSemaphoreTake(lock, portMAX_DELAY);
    bool available = pending;
    if (available) {
        if (snapshot) *snapshot = cached;
        if (error && size) snprintf(error, size, "%s", last_error);
        pending = false;
    }
    xSemaphoreGive(lock);
    return available;
}

static bool persist(const chronvs_weather_snapshot_t *snapshot) {
    weather_record_t record = {
        .updated_epoch = snapshot->updated_epoch, .temperature = snapshot->temperature_c,
        .apparent = snapshot->apparent_temperature_c, .minimum = snapshot->minimum_c,
        .maximum = snapshot->maximum_c, .code = snapshot->weather_code,
        .humidity = snapshot->humidity_percent, .version = 1,
    };
    nvs_handle_t storage;
    if (nvs_open("weather", NVS_READWRITE, &storage) != ESP_OK) return false;
    esp_err_t err = nvs_set_blob(storage, "snapshot_v1", &record, sizeof(record));
    if (err == ESP_OK) err = nvs_commit(storage);
    nvs_close(storage);
    return err == ESP_OK;
}


bool chronvs_weather_accept_phone(const chronvs_weather_snapshot_t *snapshot) {
    if (!initialized || !chronvs_weather_snapshot_valid(snapshot)) return false;
    xSemaphoreTake(lock, portMAX_DELAY);
    const bool accept = state != CHRONVS_WEATHER_FETCHING;
    if (accept) {
        cached = *snapshot;
        state = CHRONVS_WEATHER_SUCCESS;
        pending = true;
        last_error = "";
    }
    xSemaphoreGive(lock);
    /* Main task: keep the reading across reboots, as the Wi-Fi path did. */
    if (accept) persist(snapshot);
    return accept;
}

