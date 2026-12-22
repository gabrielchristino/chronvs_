#include "c3/sleep_schedule.h"

#include <string.h>

#include "c3/board.h"
#include "c3/phone_call.h"
#include "c3/phone_ota.h"
#include "c3/phone_time.h"
#include "core/app_manager.h"
#include "esp_log.h"
#include "nvs.h"
#include "services/Relogio_service.h"
#include "ui/system_ui.h"

static const char *TAG = "chronvs_sleep";
static chronvs_sleep_plan_t plan = {false, 23 * 60, 7 * 60};
static uint32_t serial;
static bool night;

void chronvs_sleep_init(void) {
    nvs_handle_t storage;
    uint32_t value;
    if (nvs_open("chronvs_sleep", NVS_READONLY, &storage) != ESP_OK) return;
    if (nvs_get_u32(storage, "plan", &value) == ESP_OK) chronvs_sleep_plan_unpack(value, &plan);
    nvs_close(storage);
    ESP_LOGI(TAG, "Sleep %s %02u:%02u-%02u:%02u", plan.enabled ? "on" : "off",
             plan.start / 60, plan.start % 60, plan.end / 60, plan.end % 60);
}

chronvs_sleep_plan_t chronvs_sleep_get(void) { return plan; }
uint32_t chronvs_sleep_serial(void) { return serial; }
bool chronvs_sleep_night(void) { return night; }

bool chronvs_sleep_set(const chronvs_sleep_plan_t *value) {
    if (!chronvs_sleep_plan_valid(value)) return false;
    if (!memcmp(value, &plan, sizeof(plan))) return true;
    nvs_handle_t storage;
    esp_err_t result = nvs_open("chronvs_sleep", NVS_READWRITE, &storage);
    if (result == ESP_OK) {
        result = nvs_set_u32(storage, "plan", chronvs_sleep_plan_pack(value));
        if (result == ESP_OK) result = nvs_commit(storage);
        nvs_close(storage);
    }
    if (result != ESP_OK) {
        ESP_LOGE(TAG, "Sleep schedule not saved: %s", esp_err_to_name(result));
        return false;
    }
    plan = *value;
    ++serial;
    ESP_LOGI(TAG, "Sleep %s %02u:%02u-%02u:%02u", plan.enabled ? "on" : "off",
             plan.start / 60, plan.start % 60, plan.end / 60, plan.end % 60);
    return true;
}

void chronvs_sleep_poll(void) {
    chronvs_time_t now;
    const bool valid = chronvs_Relogio_time(&now);
    const bool inside = valid && chronvs_sleep_in_window(&plan, now.hour * 60u + now.minute);
    if (inside != night) {
        night = inside;
        chronvs_system_ui_set_night(night);
        ESP_LOGI(TAG, "Night %s", night ? "started" : "ended");
    }
    /* Sleep only when nothing would be lost or cut short. */
    if (!night || !chronvs_system_ui_display_is_off() || chronvs_Relogio_busy() ||
        chronvs_c3_phone_time_active() || chronvs_c3_phone_call_active() || chronvs_phone_ota_active())
        return;
    const uint32_t seconds = chronvs_sleep_duration(
        chronvs_sleep_seconds_to_end(&plan, now.hour * 60u + now.minute, now.second),
        chronvs_Relogio_next_event());
    if (!seconds) return; /* An alarm or the morning is minutes away: wait awake, display off. */
    ESP_LOGI(TAG, "Deep sleep for %u s", (unsigned)seconds);
    /* Leave apps through on_hide so edits are saved, as "Desligar" does. */
    const char *active = chronvs_app_active_id();
    if (active && strcmp(active, "watch")) chronvs_app_open("watch");
    chronvs_c3_board_sleep_for(seconds);
}
