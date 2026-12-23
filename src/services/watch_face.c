#include "services/watch_face.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "nvs.h"

static const char *TAG = "chronvs_face";
static chronvs_face_t face;
static bool custom;
static uint32_t revision;

/* One face waiting for the main task; a newer one replaces it. */
static struct {
    bool ready;
    uint32_t background;
    char name[CHRONVS_FACE_NAME];
    char spec[CHRONVS_FACE_SPEC];
} inbox;
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;

static void apply(const char *name, uint32_t background, const char *spec) {
    custom = chronvs_face_parse(spec, background, &face) > 0;
    ++revision;
    ESP_LOGI(TAG, "Watch face: %s (%u elements)", custom ? name : "classic", (unsigned)face.count);
}

void chronvs_watch_face_init(void) {
    nvs_handle_t storage;
    if (nvs_open("chronvs_face", NVS_READONLY, &storage) != ESP_OK) return;
    static char spec[CHRONVS_FACE_SPEC];
    char name[CHRONVS_FACE_NAME] = "";
    uint32_t background = 0;
    size_t length = sizeof(spec);
    if (nvs_get_str(storage, "els", spec, &length) == ESP_OK) {
        length = sizeof(name);
        nvs_get_str(storage, "name", name, &length);
        nvs_get_u32(storage, "bg", &background);
        apply(name, background, spec);
    }
    nvs_close(storage);
}

const chronvs_face_t *chronvs_watch_face_get(void) { return custom ? &face : NULL; }
uint32_t chronvs_watch_face_revision(void) { return revision; }

void chronvs_watch_face_receive(const char *name, uint32_t background, const char *spec) {
    portENTER_CRITICAL(&lock);
    inbox.ready = true;
    inbox.background = background;
    snprintf(inbox.name, sizeof(inbox.name), "%s", name);
    snprintf(inbox.spec, sizeof(inbox.spec), "%s", spec);
    portEXIT_CRITICAL(&lock);
}

void chronvs_watch_face_poll(void) {
    static char spec[CHRONVS_FACE_SPEC];
    char name[CHRONVS_FACE_NAME];
    uint32_t background;
    portENTER_CRITICAL(&lock);
    const bool ready = inbox.ready;
    if (ready) {
        inbox.ready = false;
        background = inbox.background;
        memcpy(name, inbox.name, sizeof(name));
        memcpy(spec, inbox.spec, sizeof(spec));
    }
    portEXIT_CRITICAL(&lock);
    if (!ready) return;
    nvs_handle_t storage;
    esp_err_t result = nvs_open("chronvs_face", NVS_READWRITE, &storage);
    if (result == ESP_OK) {
        result = nvs_set_str(storage, "els", spec);
        if (result == ESP_OK) result = nvs_set_str(storage, "name", name);
        if (result == ESP_OK) result = nvs_set_u32(storage, "bg", background);
        if (result == ESP_OK) result = nvs_commit(storage);
        nvs_close(storage);
    }
    if (result != ESP_OK) ESP_LOGE(TAG, "Watch face not saved: %s", esp_err_to_name(result));
    apply(name, background, spec);
}
