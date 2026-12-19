#include "apps/app_catalog.h"
#include "apps/phone_controls_app.h"
#include "c3/board.h"
#include "c3/phone_call.h"
#include "c3/phone_notification_ui.h"
#include "c3/phone_time.h"
#include "c3/power_menu.h"
#include "c3/time.h"
#include "core/app_manager.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "platform/panel_autotest.h"
#include "services/Relogio_service.h"
#include "services/phone_calendar.h"
#include "services/weather_service.h"
#include "ui/Relogio_alert.h"
#include "ui/system_ui.h"

/* Peak use of the LVGL heap (LV_MEM_SIZE in c3/lv_conf.h), logged when it
 * grows, to size the heap against the internal RAM the BLE stack needs. */
static void lvgl_memory_log(void) {
    static uint32_t peak, last_check;
    if (lv_tick_elaps(last_check) < 1000) return;
    last_check = lv_tick_get();
    lv_mem_monitor_t monitor;
    lv_mem_monitor(&monitor);
    /* max_used is not maintained by the TLSF allocator in LVGL 8.3. */
    const uint32_t used = monitor.total_size - monitor.free_size;
    if (used <= peak + 1024) return;
    peak = used;
    ESP_LOGI("chronvs_lvgl", "LVGL heap peak %u of %u bytes (biggest free %u, frag %u%%)",
             (unsigned)used, (unsigned)monitor.total_size, (unsigned)monitor.free_biggest_size,
             (unsigned)monitor.frag_pct);
}

void app_main(void) {
    esp_err_t storage = nvs_flash_init();
    if (storage != ESP_OK) ESP_LOGE("chronvs", "NVS: %s", esp_err_to_name(storage));
    chronvs_c3_board_init();
    chronvs_Relogio_init();
    chronvs_phone_calendar_init();
    chronvs_weather_init();
    chronvs_c3_time_init();
    chronvs_app_manager_init(lv_scr_act());
    if (!chronvs_apps_register_all() || !chronvs_app_open("watch")) {
        ESP_LOGE("chronvs", "Could not start the watch");
        return;
    }
    chronvs_panel_autotest_init();
    int64_t tick_us = esp_timer_get_time();
    bool boot_was_pressed = false;
    while (true) {
        const int64_t now = esp_timer_get_time();
        const uint32_t elapsed_ms = (now - tick_us) / 1000;
        tick_us += elapsed_ms * 1000LL;
        lv_tick_inc(elapsed_ms);
        if (!chronvs_c3_power_menu_poll()) {
            chronvs_c3_phone_time_poll();
            chronvs_phone_locator_poll();
            if (!chronvs_c3_phone_time_active()) chronvs_c3_time_poll();
            chronvs_Relogio_poll();
            chronvs_phone_calendar_poll();
            const bool boot_pressed = chronvs_c3_boot_pressed();
            if (boot_pressed && !boot_was_pressed) chronvs_system_ui_notify_activity();
            boot_was_pressed = boot_pressed;
            chronvs_Relogio_alert_poll();
            chronvs_c3_phone_call_poll();
            chronvs_c3_notification_ui_poll();
        }
        lv_timer_handler();
        lvgl_memory_log();
        chronvs_panel_autotest_poll();
        vTaskDelay(1);
    }
}
