#include "c3/sleep_schedule.h"

#include <string.h>
#include <time.h>

#include "c3/board.h"
#include "c3/phone_call.h"
#include "c3/phone_ota.h"
#include "c3/phone_time.h"
#include "core/app_manager.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "nvs.h"
#include "services/Relogio_service.h"
#include "services/phone_calendar.h"
#include "services/phone_notifications.h"
#include "ui/system_ui.h"

static const char *TAG = "chronvs_sleep";
static chronvs_sleep_plan_t plan = {false, 23 * 60, 7 * 60};
static uint32_t serial;
static bool night;
static chronvs_link_mode_t link_mode;
static const char *const link_names[] = {"always", "every 2 min", "display on"};

/* The log ring lives in RAM and the Bluetooth is off at night, so a short
 * history of the last sleeps stays in RTC memory, which deep sleep keeps,
 * and every boot writes it to the log: the morning connection delivers the
 * whole night. Times are local seconds since 1970 (as the system clock). */
#define HISTORY 8
#define HISTORY_MAGIC 0x534C5031u /* "SLP1" */
typedef struct {
    uint32_t slept, planned, woke;
    uint8_t cause; /* 0 not woken yet, 1 timer, 2 touch, 3 other. */
} sleep_record_t;
static RTC_NOINIT_ATTR struct {
    uint32_t magic, count;
    sleep_record_t records[HISTORY];
} history;

static void hhmm(uint32_t seconds, char *out) {
    const time_t value = seconds;
    struct tm tm;
    localtime_r(&value, &tm);
    strftime(out, 6, "%H:%M", &tm);
}

static void report_history(void) {
    if (history.magic != HISTORY_MAGIC || history.count > 1000000) {
        memset(&history, 0, sizeof(history));
        history.magic = HISTORY_MAGIC;
        return;
    }
    if (!history.count) return;
    sleep_record_t *last = &history.records[(history.count - 1) % HISTORY];
    /* Only the boot that ends a night sleep writes the history (not PERIODIC naps). */
    if (last->cause) return;
    const esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
    last->cause = cause == ESP_SLEEP_WAKEUP_TIMER ? 1 : cause == ESP_SLEEP_WAKEUP_GPIO ? 2 : 3;
    last->woke = (uint32_t)time(NULL);
    static const char *const causes[] = {"?", "timer", "touch", "reset"};
    const uint32_t first = history.count > HISTORY ? history.count - HISTORY : 0;
    for (uint32_t i = first; i < history.count; ++i) {
        const sleep_record_t *r = &history.records[i % HISTORY];
        char slept[6], woke[6], planned[6];
        hhmm(r->slept, slept);
        hhmm(r->woke, woke);
        hhmm(r->slept + r->planned, planned);
        ESP_LOGI(TAG, "Sleep %u: %s -> %s by %s after %u s (planned %s)", (unsigned)(i + 1), slept, woke,
                 causes[r->cause < 4 ? r->cause : 0], (unsigned)(r->woke - r->slept), planned);
    }
}

static void record_sleep(uint32_t seconds) {
    sleep_record_t *r = &history.records[history.count % HISTORY];
    *r = (sleep_record_t){.slept = (uint32_t)time(NULL), .planned = seconds};
    ++history.count;
}

void chronvs_sleep_init(void) {
    report_history();
    nvs_handle_t storage;
    uint32_t value;
    if (nvs_open("chronvs_sleep", NVS_READONLY, &storage) != ESP_OK) return;
    if (nvs_get_u32(storage, "plan", &value) == ESP_OK) chronvs_sleep_plan_unpack(value, &plan);
    if (nvs_get_u32(storage, "link", &value) == ESP_OK && value < CHRONVS_LINK_COUNT)
        link_mode = (chronvs_link_mode_t)value;
    nvs_close(storage);
    ESP_LOGI(TAG, "Phone link: %s", link_names[link_mode]);
    ESP_LOGI(TAG, "Sleep %s %02u:%02u-%02u:%02u", plan.enabled ? "on" : "off",
             plan.start / 60, plan.start % 60, plan.end / 60, plan.end % 60);
}

chronvs_sleep_plan_t chronvs_sleep_get(void) { return plan; }
uint32_t chronvs_sleep_serial(void) { return serial; }
/* Fresh, not the value of the last poll: phone_time asks it at boot before
 * the first poll. */
bool chronvs_sleep_night(void) {
    chronvs_time_t now;
    return chronvs_Relogio_time(&now) && chronvs_sleep_in_window(&plan, now.hour * 60u + now.minute);
}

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

/* 0 seconds: only a touch wakes the watch. */
static void enter_sleep(uint32_t seconds, const char *why) {
    ESP_LOGI(TAG, "Deep sleep for %u s (%s)", (unsigned)seconds, why);
    /* Leave apps through on_hide so edits are saved, as "Desligar" does. */
    const char *active = chronvs_app_active_id();
    if (active && strcmp(active, "watch")) chronvs_app_open("watch");
    chronvs_phone_notifications_keep();
    chronvs_c3_board_sleep_for(seconds);
}

chronvs_link_mode_t chronvs_link_mode(void) { return link_mode; }

bool chronvs_link_mode_set(chronvs_link_mode_t mode) {
    if (mode >= CHRONVS_LINK_COUNT) return false;
    if (mode == link_mode) return true;
    nvs_handle_t storage;
    esp_err_t result = nvs_open("chronvs_sleep", NVS_READWRITE, &storage);
    if (result == ESP_OK) {
        result = nvs_set_u32(storage, "link", mode);
        if (result == ESP_OK) result = nvs_commit(storage);
        nvs_close(storage);
    }
    if (result != ESP_OK) {
        ESP_LOGE(TAG, "Phone link mode not saved: %s", esp_err_to_name(result));
        return false;
    }
    link_mode = mode;
    ++serial;
    ESP_LOGI(TAG, "Phone link: %s", link_names[mode]);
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
    const bool display_off = chronvs_system_ui_display_is_off();
    /* ALWAYS steps down to deep sleep while the phone is away. */
    const chronvs_link_mode_t mode = chronvs_c3_phone_link_mode();
    static chronvs_link_mode_t logged = CHRONVS_LINK_COUNT;
    if (mode != logged) {
        if (mode != link_mode) ESP_LOGI(TAG, "Phone away: link as %s", link_names[mode]);
        logged = mode;
    }
    chronvs_c3_phone_link_allow_hold(!night && (mode == CHRONVS_LINK_ALWAYS || !display_off));
    /* Sleep only when nothing would be lost or cut short. */
    if ((!night && mode == CHRONVS_LINK_ALWAYS) || !display_off || chronvs_Relogio_busy() ||
        chronvs_c3_phone_time_active() || chronvs_c3_phone_call_active() || chronvs_phone_ota_active() ||
        chronvs_phone_ota_unconfirmed())
        return;
    /* At night for up to an hour (sleep_plan.h: the IP5306 cut a whole
     * night's sleep), then a short Bluetooth window and back to sleep; in
     * PERIODIC until the next Bluetooth window; in SCREEN until a
     * touch or the next alarm. All open a window right after the timer wake. */
    int64_t event = chronvs_Relogio_next_event();
    if (!night) { /* By day, calendar alerts too: a nap may last 5 min. */
        const int64_t calendar = chronvs_phone_calendar_next_alert();
        if (calendar >= 0 && (event < 0 || calendar < event)) event = calendar;
    }
    if (!night && mode == CHRONVS_LINK_SCREEN) {
        const int32_t wait = chronvs_sleep_screen_duration(event);
        if (wait < 0) return; /* Almost time: wait awake, display off. */
        enter_sleep((uint32_t)wait, wait ? "until the next alarm" : "until a touch");
        return;
    }
    const uint32_t seconds = night
        ? chronvs_sleep_duration(chronvs_sleep_seconds_to_end(&plan, now.hour * 60u + now.minute, now.second), event)
        : chronvs_sleep_periodic_duration(chronvs_c3_phone_time_seconds_to_window(), event);
    if (!seconds) return; /* An alarm or the morning is minutes away: wait awake, display off. */
    if (night) record_sleep(seconds); /* PERIODIC naps would push the night out of the history. */
    enter_sleep(seconds, night ? "night" : "until the next window");
}
