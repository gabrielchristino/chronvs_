#include <stdatomic.h>
#include "c3/phone_features.h"

#include "apps/watch_app.h"
#include "esp_log.h"
#include "esp_timer.h"
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "services/weather_data.h"

static const char *TAG = "chronvs_phone";
enum { ALARMS = 1, WEATHER = 2, TRACK = 4, PLAYING = 8, FIND = 16, CALL = 32, STATUS = 64, CAMERA = 128, NAV = 256 };
static struct {
    unsigned flags;
    chronvs_phone_alarm_t alarms[CHRONVS_PHONE_ALARM_LIMIT];
    chronvs_weather_snapshot_t weather;
    chronvs_phone_track_t track;
    chronvs_phone_call_t call;
    chronvs_phone_status_t status;
    chronvs_camera_state_t camera;
    chronvs_phone_nav_t nav;
    unsigned shots;
    bool playing, find;
} inbox;
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;

static int64_t find_until_us;
static chronvs_phone_track_t current_track;
static bool playing;
static chronvs_phone_call_t current_call;
static atomic_bool calendar_sync;
static chronvs_phone_status_t phone_status;
static bool phone_status_known;
static chronvs_phone_nav_t nav_step;
static int64_t nav_at_us;
static uint32_t nav_serial;

bool chronvs_phone_nav_get(chronvs_phone_nav_t *out, uint32_t *serial) {
    *out = nav_step;
    *serial = nav_serial;
    return nav_at_us && esp_timer_get_time() - nav_at_us < 600000000LL;
}

static chronvs_camera_state_t camera_state;
static unsigned camera_shots;

chronvs_camera_state_t chronvs_phone_camera_state(unsigned *shots) {
    if (shots) *shots = camera_shots;
    return camera_state;
}

void chronvs_phone_camera_reset(void) {
    camera_state = CHRONVS_CAMERA_UNKNOWN;
    camera_shots = 0;
}

bool chronvs_phone_status_get(chronvs_phone_status_t *out) {
    *out = phone_status;
    return phone_status_known;
}

void chronvs_phone_status_set_ringer(chronvs_ringer_t ringer) { phone_status.ringer = (uint8_t)ringer; }

bool chronvs_phone_calendar_sync_requested(void) { return atomic_exchange(&calendar_sync, false); }

void chronvs_phone_features_receive(const chronvs_phone_feature_t *packet) {
    /* The calendar bank has its own lock and accepts bursts from a sync. */
    if (packet->kind == CHRONVS_PHONE_FEATURE_CALENDAR) {
        chronvs_phone_calendar_put(&packet->data.event);
        return;
    }
    if (packet->kind == CHRONVS_PHONE_FEATURE_CALENDAR_REMOVE) {
        chronvs_phone_calendar_remove(packet->data.id);
        return;
    }
    if (packet->kind == CHRONVS_PHONE_FEATURE_CALENDAR_SYNC) {
        atomic_store(&calendar_sync, true);
        return;
    }
    portENTER_CRITICAL(&lock);
    switch (packet->kind) {
        case CHRONVS_PHONE_FEATURE_ALARMS:
            for (unsigned i = 0; i < CHRONVS_PHONE_ALARM_LIMIT; ++i)
                inbox.alarms[i] = packet->data.alarms[i];
            inbox.flags |= ALARMS;
            break;
        case CHRONVS_PHONE_FEATURE_WEATHER:
            inbox.weather = packet->data.weather;
            inbox.flags |= WEATHER;
            break;
        case CHRONVS_PHONE_FEATURE_TRACK:
            inbox.track = packet->data.music;
            inbox.flags |= TRACK;
            break;
        case CHRONVS_PHONE_FEATURE_PLAYING:
            inbox.playing = packet->data.active;
            inbox.flags |= PLAYING;
            break;
        case CHRONVS_PHONE_FEATURE_FIND:
            inbox.find = packet->data.active;
            inbox.flags |= FIND;
            break;
        case CHRONVS_PHONE_FEATURE_CALL:
            inbox.call = packet->data.call;
            inbox.flags |= CALL;
            break;
        case CHRONVS_PHONE_FEATURE_STATUS:
            inbox.status = packet->data.status;
            inbox.flags |= STATUS;
            break;
        case CHRONVS_PHONE_FEATURE_NAV:
            inbox.nav = packet->data.nav;
            inbox.flags |= NAV;
            break;
        case CHRONVS_PHONE_FEATURE_CAMERA:
            inbox.camera = (chronvs_camera_state_t)packet->data.id;
            if (inbox.camera == CHRONVS_CAMERA_SHOT) ++inbox.shots;
            inbox.flags |= CAMERA;
            break;
        case CHRONVS_PHONE_FEATURE_CALENDAR:
        case CHRONVS_PHONE_FEATURE_CALENDAR_REMOVE:
        case CHRONVS_PHONE_FEATURE_CALENDAR_SYNC:
        case CHRONVS_PHONE_FEATURE_NONE:
            break;
    }
    portEXIT_CRITICAL(&lock);
}

void chronvs_phone_features_poll(void) {
    portENTER_CRITICAL(&lock);
    if (!inbox.flags) {
        portEXIT_CRITICAL(&lock);
        return;
    }
    const typeof(inbox) pending = inbox;
    inbox.flags = 0;
    inbox.shots = 0;
    portEXIT_CRITICAL(&lock);
    if (pending.flags & ALARMS) {
        const bool saved = chronvs_alarm_import_phone(pending.alarms);
        if (saved) ESP_LOGI(TAG, "Phone alarms applied");
        else ESP_LOGW(TAG, "Could not save phone alarms");
    }
    if (pending.flags & WEATHER) {
        chronvs_time_t now = {0};
        chronvs_weather_snapshot_t sample = pending.weather;
        if (chronvs_Relogio_time(&now)) {
            sample.updated_epoch = chronvs_weather_local_epoch(&now);
            if (chronvs_weather_accept_phone(&sample)) {
                chronvs_watch_app_refresh();
                ESP_LOGI(TAG, "Phone weather applied");
            }
        }
    }
    if (pending.flags & NAV) {
        nav_step = pending.nav;
        nav_at_us = esp_timer_get_time();
        ++nav_serial;
    }
    if (pending.flags & CAMERA) {
        camera_state = pending.camera;
        camera_shots += pending.shots;
    }
    if (pending.flags & STATUS) {
        /* The faces show the phone battery and alarm: redraw on a change. */
        const bool changed = !phone_status_known || phone_status.battery != pending.status.battery ||
                             phone_status.alarm_minute != pending.status.alarm_minute;
        phone_status = pending.status;
        phone_status_known = true;
        if (changed) chronvs_watch_app_refresh();
    }
    if (pending.flags & TRACK) current_track = pending.track;
    if (pending.flags & PLAYING) playing = pending.playing;
    if (pending.flags & CALL) {
        if (pending.call.state == CHRONVS_CALL_ENDED) {
            current_call.state = CHRONVS_CALL_NONE;
        } else {
            /* Gadgetbridge may omit the caller in later state changes. */
            const chronvs_phone_call_t previous = current_call;
            current_call = pending.call;
            if (!current_call.name[0] && previous.state) strcpy(current_call.name, previous.name);
            if (!current_call.number[0] && previous.state) strcpy(current_call.number, previous.number);
        }
        ESP_LOGI(TAG, "Phone call state %u", (unsigned)pending.call.state);
    }
    if (pending.flags & FIND) {
        find_until_us = pending.find ? esp_timer_get_time() + 30000000LL : 0;
        ESP_LOGI(TAG, "Find watch %s", pending.find ? "started" : "stopped");
    }
}

bool chronvs_phone_find_requested(void) { return find_until_us > esp_timer_get_time(); }
void chronvs_phone_find_stop(void) {
    if (find_until_us) ESP_LOGI(TAG, "Find watch stopped on the watch");
    find_until_us = 0;
}

void chronvs_phone_music_status(chronvs_phone_track_t *track, bool *is_playing) {
    *track = current_track;
    *is_playing = playing;
}

void chronvs_phone_call_status(chronvs_phone_call_t *call) { *call = current_call; }
void chronvs_phone_call_clear(void) { current_call.state = CHRONVS_CALL_NONE; }
