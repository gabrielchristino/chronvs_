/* Firmware entry for the ESP32-2424S012C: initializes NVS, the board and
 * the services, registers the apps, opens the watch face and runs the main
 * loop, which polls every service and then lv_timer_handler(). LVGL is only
 * used from this task. */
#include "apps/app_catalog.h"
#include "apps/phone_controls_app.h"
#include "c3/board.h"
#include "c3/ota_ui.h"
#include "c3/phone_call.h"
#include "c3/phone_log.h"
#include "c3/phone_ota.h"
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
#include "services/watch_face.h"
#include "services/Relogio_service.h"
#include "services/phone_calendar.h"
#include "services/weather_service.h"
#include "ui/Relogio_alert.h"
#include "ui/system_ui.h"
#include "ui/top_clock.h"
#include "c3/sleep_schedule.h"
#include "services/phone_notifications.h"

/* Peak use of the LVGL heap (LV_MEM_SIZE in c3/lv_conf.h), logged when it
 * grows, to size the heap against the internal RAM the BLE stack needs. */
static void lvgl_memory_log(void) {
    static uint32_t peak, last_check, switched_at;
    static const char *shown_app;
    lv_mem_monitor_t monitor;
    /* Review item 1 (docs/c3-revisao.md): heap use shortly after each app
     * switch, once its screen is built and the settle animation is over. */
    const char *app = chronvs_app_active_id();
    if (app != shown_app) {
        /* Absolute use only: an app's screen is built before it becomes the
         * active one (preview), so a delta from the switch would miss it. */
        shown_app = app;
        switched_at = lv_tick_get() | 1;
    } else if (switched_at && lv_tick_elaps(switched_at) >= 600) {
        switched_at = 0;
        lv_mem_monitor(&monitor);
        const uint32_t now_used = monitor.total_size - monitor.free_size;
        ESP_LOGI("chronvs_lvgl", "App %s: LVGL used %u, biggest free %u", app ? app : "-",
                 (unsigned)now_used, (unsigned)monitor.free_biggest_size);
    }
    if (lv_tick_elaps(last_check) < 1000) return;
    last_check = lv_tick_get();
    lv_mem_monitor(&monitor);
    /* max_used is not maintained by the TLSF allocator in LVGL 8.3. */
    const uint32_t used = monitor.total_size - monitor.free_size;
    if (used <= peak + 1024) return;
    peak = used;
    ESP_LOGI("chronvs_lvgl", "LVGL heap peak %u of %u bytes (biggest free %u, frag %u%%)",
             (unsigned)used, (unsigned)monitor.total_size, (unsigned)monitor.free_biggest_size,
             (unsigned)monitor.frag_pct);
}

#if CHRONVS_LOW_POWER
#include "esp_pm.h"
/* While the display is on, nothing changes: full speed, no light sleep (the
 * measured SPI and frame timing depend on it). Off, the CPU may drop to 40 MHz
 * and light-sleep between tasks. */
static esp_pm_lock_handle_t cpu_lock, sleep_lock;

/* Light sleep seen from the inside, for the log: the board cannot measure its
 * current. Written by the idle task right after each nap. */
static volatile uint32_t nap_us, nap_count, nap_failed;

static esp_err_t nap_ended(int64_t slept_us, void *arg) {
    (void)arg;
    /* Too short to try, or refused by a pending wake source. */
    if (slept_us < 1000) ++nap_failed;
    else {
        nap_us += (uint32_t)slept_us;
        ++nap_count;
    }
    return ESP_OK;
}

/* One line per 10 min with the display off, or when it lights after 1 min. */
static void nap_log(int64_t now, bool dark) {
    enum { REPORT_US = 600000000, MIN_US = 60000000 };
    static int64_t since;
    static uint32_t slept, count, failed;
    if (since && (!dark || now - since >= REPORT_US)) {
        const uint32_t wall = (uint32_t)(now - since), asleep = nap_us - slept, naps = nap_count - count;
        if (wall >= MIN_US)
            ESP_LOGI("chronvs_power", "Dark %u s: asleep %u.%u%%, %u naps (%u.%u/s), awake %u us each, %u refused",
                     (unsigned)(wall / 1000000), (unsigned)(asleep / (wall / 1000) / 10),
                     (unsigned)(asleep / (wall / 1000) % 10), (unsigned)naps,
                     (unsigned)(naps / (wall / 1000000)), (unsigned)(naps * 10ull / (wall / 1000000) % 10),
                     (unsigned)(naps && wall > asleep ? (wall - asleep) / naps : 0), (unsigned)(nap_failed - failed));
        since = 0;
    }
    if (dark && !since) {
        since = now;
        slept = nap_us;
        count = nap_count;
        failed = nap_failed;
    }
}

static void low_power_init(void) {
    const esp_pm_config_t config = {.max_freq_mhz = 160, .min_freq_mhz = 40, .light_sleep_enable = true};
    esp_err_t result = esp_pm_configure(&config);
    if (result == ESP_OK) result = esp_pm_lock_create(ESP_PM_CPU_FREQ_MAX, 0, "display", &cpu_lock);
    if (result == ESP_OK) result = esp_pm_lock_create(ESP_PM_NO_LIGHT_SLEEP, 0, "display", &sleep_lock);
    chronvs_c3_board_keep_pins();
    esp_pm_sleep_cbs_register_config_t naps = {.exit_cb = nap_ended};
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_pm_light_sleep_register_cbs(&naps));
    ESP_LOGI("chronvs_power", "Light sleep with the display off: %s", esp_err_to_name(result));
}

static void low_power_hold(bool hold) {
    static bool held;
    if (!cpu_lock || !sleep_lock || hold == held) return;
    held = hold;
    if (hold) {
        esp_pm_lock_acquire(cpu_lock);
        esp_pm_lock_acquire(sleep_lock);
    } else {
        esp_pm_lock_release(sleep_lock);
        esp_pm_lock_release(cpu_lock);
    }
}
#endif

void app_main(void) {
    chronvs_phone_log_init();
    chronvs_phone_ota_boot_check();
    esp_err_t storage = nvs_flash_init();
    if (storage != ESP_OK) ESP_LOGE("chronvs", "NVS: %s", esp_err_to_name(storage));
    chronvs_c3_board_init();
    chronvs_Relogio_init();
    chronvs_phone_calendar_init();
    chronvs_weather_init();
    chronvs_watch_face_init();
    chronvs_c3_time_init();
    chronvs_sleep_init();
    chronvs_phone_notifications_init(); /* Kept across deep sleep. */
    chronvs_app_manager_init(lv_scr_act());
    if (!chronvs_apps_register_all() || !chronvs_app_open("watch")) {
        ESP_LOGE("chronvs", "Could not start the watch");
        return;
    }
    chronvs_top_clock_init();
#if CHRONVS_LOW_POWER
    low_power_init();
    low_power_hold(true);
#endif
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
            chronvs_Relogio_poll();
            chronvs_phone_calendar_poll();
            const bool boot_pressed = chronvs_c3_boot_pressed();
            if (boot_pressed && !boot_was_pressed) chronvs_system_ui_notify_activity();
            boot_was_pressed = boot_pressed;
            chronvs_Relogio_alert_poll();
            chronvs_c3_phone_call_poll();
            chronvs_c3_notification_ui_poll();
            chronvs_sleep_poll();
        }
        chronvs_c3_ota_ui_poll();
        lv_timer_handler();
        lvgl_memory_log();
        chronvs_phone_ota_poll();
        chronvs_panel_autotest_poll();
#if CHRONVS_LOW_POWER
        /* Display off: wait long enough for tickless idle to light-sleep; touch
         * is still polled every 100 ms and the first tap only wakes the display. */
        const bool idle = chronvs_system_ui_display_is_off();
        nap_log(now, idle);
        low_power_hold(!idle);
        vTaskDelay(idle ? pdMS_TO_TICKS(100) : 1);
#else
        vTaskDelay(1);
#endif
    }
}
