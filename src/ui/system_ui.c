/* System layer above every app: the quick panel (top tray with the 2-3-2
 * circles: profile, ECO, power, phone, weather, brightness, Ajustes, and the
 * outer ring around them: flashlight above, Localizar celular below), the
 * watch-face gestures that open it or the launcher, and the display power
 * policy (active -> dimmed -> off after inactivity, brightness and ECO
 * saved in NVS, first touch on a dark screen only wakes it). Gesture and
 * timing limits are in docs/interface.md. LVGL task only. */
#include "ui/system_ui.h"
#include "ui/panel_motion.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "esp_err.h"
#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"

#include "c3/board.h"
#include "c3/phone_features.h"
#include "c3/phone_time.h"
#include "c3/power_menu.h"
#include "core/app_manager.h"
#include "apps/watch_app.h"
#include "ui/control_style.h"
#include "services/weather_service.h"
#include "ui/weather_icon.h"
#include "ui/icon_draw.h"


#define COLOR_PANEL       0x26302B
#define COLOR_TEXT        0xF2F2E9
#define COLOR_TEXT_DIM    0xB7C0B5
#define COLOR_ACCENT      0xF2B84B
#define SHORTCUT_FONT (CHRONVS_FONT_18)

#define DEFAULT_BRIGHTNESS 70
#define DIM_BRIGHTNESS 12
#define ECO_MAX_BRIGHTNESS 35
#define ECO_DIM_BRIGHTNESS 5
#define ECO_DIM_AFTER_MS 5000
#define ECO_OFF_AFTER_MS 15000
#define POWER_TIMER_PERIOD_MS 500
#define CLOCK_REDRAW_PERIOD_MS 1000
#define CLOCK_HOLD_MS 600
#define CLOCK_HOLD_SLOP CHRONVS_PX(12)
#define MENU_EDGE_START_Y CHRONVS_PX(90)
#define MENU_DRAG_SLOP CHRONVS_PX(5)
#define MENU_DRAG_FRAME_MS 20
#define MENU_OPEN_COMMIT_DISTANCE CHRONVS_PX(120)
#define MENU_OPEN_FOLLOW_GAIN 2
#define APP_SWIPE_COMMIT_DISTANCE CHRONVS_PX(120)
#define APP_SWIPE_FOLLOW_GAIN 2

typedef enum {
    DISPLAY_ACTIVE,
    DISPLAY_DIMMED,
    DISPLAY_OFF,
} display_state_t;

typedef struct {
    uint32_t dim_after_ms;
    uint32_t off_after_ms;
    const char *label;
} power_profile_t;

static const power_profile_t power_profiles[] = {
    {15000, 45000, "AUTO 15s / 45s"},
    {30000, 120000, "AUTO 30s / 2min"},
    {UINT32_MAX, UINT32_MAX, "SEMPRE LIGADA"},
    {5000, 10000, "AUTO 5s / 10s"}, /* Last, so stored values keep their meaning. */
};

static const char *power_profile_short_labels[] = {"15s", "30s", "ON", "5s"};

static const char *TAG = "controls";
static lv_obj_t *clock_surface;
static lv_obj_t *settings_panel;
static lv_obj_t *brightness_label;
static lv_obj_t *profile_label;
static lv_obj_t *brightness_control;
static lv_obj_t *profile_button;
static lv_obj_t *battery_button;
static lv_obj_t *phone_button, *phone_symbol, *phone_value;
static chronvs_phone_status_t phone_shown;
static bool phone_shown_known, phone_drawn;
static lv_obj_t *settings_button;
static lv_obj_t *power_button;
static lv_obj_t *weather_label;
static lv_obj_t *weather_button;
static lv_obj_t *weather_symbol;
static chronvs_weather_snapshot_t weather_snapshot;
static lv_obj_t *battery_eco_label;
static lv_obj_t *brightness_symbol;

/* Static brightness symbol: no bitmap or animation. */
static void quick_symbol_draw(lv_event_t *event) {
    lv_obj_t *symbol = lv_event_get_target(event);
    lv_area_t bounds;
    lv_obj_get_coords(symbol, &bounds);
    lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(event);
    const lv_color_t color = lv_obj_get_style_text_color(symbol, LV_PART_MAIN);
    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.bg_color = rect.border_color = color;
    rect.radius = LV_RADIUS_CIRCLE;
    lv_area_t center = {bounds.x1+CHRONVS_PX(7),bounds.y1+CHRONVS_PX(7),bounds.x1+CHRONVS_PX(16),bounds.y1+CHRONVS_PX(16)};
    lv_draw_rect(ctx, &rect, &center);
    static const int8_t rays[8][4] = {
        {11,1,11,4},{11,19,11,22},{1,11,4,11},{19,11,22,11},
        {4,4,6,6},{17,17,19,19},{4,19,6,17},{17,6,19,4},
    };
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.color = color;
    line.width = CHRONVS_PX(2);
    line.round_start = line.round_end = true;
    for (unsigned i=0; i<8; ++i) {
        lv_point_t a = {bounds.x1+CHRONVS_PX(rays[i][0]),bounds.y1+CHRONVS_PX(rays[i][1])};
        lv_point_t b = {bounds.x1+CHRONVS_PX(rays[i][2]),bounds.y1+CHRONVS_PX(rays[i][3])};
        lv_draw_line(ctx, &line, &a, &b);
    }
}

static lv_obj_t *create_quick_symbol(lv_obj_t *parent) {
    lv_obj_t *symbol = lv_obj_create(parent);
    lv_obj_remove_style_all(symbol);
    lv_obj_set_size(symbol, CHRONVS_PX(24), CHRONVS_PX(24));
    lv_obj_align(symbol, LV_ALIGN_CENTER, 0, CHRONVS_PX(-11));
    lv_obj_clear_flag(symbol, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(symbol, quick_symbol_draw, LV_EVENT_DRAW_MAIN, NULL);
    return symbol;
}
static lv_timer_t *clock_animation_timer;
static nvs_handle_t settings_storage;
static uint8_t selected_brightness = DEFAULT_BRIGHTNESS;
static uint8_t selected_profile;
static uint32_t settings_serial = 1; /* Grows on every change made on the watch. */
static bool eco_enabled;
/* Keep persisted IDs: 100% was already stored as 2; 10% (for a dark room)
 * came last, on 23/12/2026. */
enum { LIGHT_ECO, LIGHT_50, LIGHT_100, LIGHT_75, LIGHT_35, LIGHT_10, LIGHT_MODE_COUNT };
static const uint8_t lighting_next_mode[LIGHT_MODE_COUNT] = {
    [LIGHT_ECO] = LIGHT_50, [LIGHT_50] = LIGHT_75, [LIGHT_75] = LIGHT_100,
    [LIGHT_100] = LIGHT_10, [LIGHT_10] = LIGHT_35, [LIGHT_35] = LIGHT_50,
};
static uint8_t lighting_mode = LIGHT_50;
static bool lighting_mode_saved;

static void select_lighting_mode(uint8_t mode) {
    lighting_mode = mode;
    eco_enabled = mode == LIGHT_ECO;
    selected_brightness = (eco_enabled || mode == LIGHT_35) ? ECO_MAX_BRIGHTNESS : mode == LIGHT_10 ? 10 :
                          mode == LIGHT_50 ? 50 : mode == LIGHT_75 ? 75 : 100;
}
static uint8_t output_brightness = UINT8_MAX;
static display_state_t display_state = DISPLAY_ACTIVE;
static uint32_t last_activity_tick;
static bool wake_only_contact;
static bool touch_contact_active;
static bool menu_open;
static bool menu_dragging;
static bool menu_suppress_click;
static bool clock_swipe_candidate;
static bool clock_side_swipe; /* Sideways on the face: a quick screen on release. */
static bool app_swipe_dragging;
static bool clock_hold_candidate;
static bool clock_hold_active;
static uint32_t clock_press_tick;
static int16_t gesture_start_x;
static int16_t gesture_start_y;
static int16_t menu_gesture_start_y;
static uint32_t last_menu_drag_tick;
static uint32_t last_app_drag_tick;

static void animate_menu(bool open);

static void mark_activity(void) {
    last_activity_tick = lv_tick_get();
    lv_disp_trig_activity(NULL);
}

/* Flashlight: a white screen at full backlight until a tap, or
 * TORCH_MAX_MS, so a forgotten one does not drain the battery. */
#define TORCH_MAX_MS (5 * 60 * 1000)
static lv_obj_t *torch;
static uint32_t torch_tick;

static lv_obj_t *wake_guard;
static void wake_guard_event(lv_event_t *event) {
    (void)event;
    lv_indev_wait_release(lv_indev_get_act());
    chronvs_system_ui_notify_activity();
}

static void set_output_brightness(uint8_t brightness) {
    if (brightness == output_brightness) return;
    output_brightness = brightness;
    chronvs_c3_backlight(brightness);
}

static lv_obj_t *beacon;

static uint8_t active_output_brightness(void) {
    if (torch || beacon) return 100;
    return eco_enabled && selected_brightness > ECO_MAX_BRIGHTNESS
               ? ECO_MAX_BRIGHTNESS : selected_brightness;
}

static void set_display_state(display_state_t state);

/* Find my watch (GB "find" from the phone): full light, the screen
 * blinking yellow and dark every BEACON_BLINK_MS, until a tap or the
 * phone's stop or timeout (phone_features.c). */
#define BEACON_BLINK_MS 500
static lv_timer_t *beacon_timer;
static lv_obj_t *beacon_title, *beacon_hint;
static bool beacon_lit;

static void beacon_paint(void) {
    const uint32_t back = beacon_lit ? CHRONVS_UI_ACCENT : 0x000000;
    const uint32_t front = beacon_lit ? CHRONVS_UI_PANEL : CHRONVS_UI_ACCENT;
    lv_obj_set_style_bg_color(beacon, lv_color_hex(back), 0);
    lv_obj_set_style_text_color(beacon_title, lv_color_hex(front), 0);
    lv_obj_set_style_text_color(beacon_hint, lv_color_hex(beacon_lit ? CHRONVS_UI_PANEL : CHRONVS_UI_TEXT), 0);
}

static void beacon_blink(lv_timer_t *timer) {
    (void)timer;
    beacon_lit = !beacon_lit;
    beacon_paint();
}

static void beacon_close(void) {
    if (!beacon) return;
    lv_timer_del(beacon_timer);
    beacon_timer = NULL;
    lv_obj_del(beacon);
    beacon = NULL;
    mark_activity();
    if (display_state == DISPLAY_ACTIVE) set_output_brightness(active_output_brightness());
    ESP_LOGI(TAG, "Find watch screen closed");
}

static void beacon_event(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    chronvs_phone_find_stop();
    beacon_close();
}

static void beacon_open(void) {
    if (beacon) return;
    beacon = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(beacon);
    lv_obj_set_size(beacon, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_opa(beacon, LV_OPA_COVER, 0);
    lv_obj_clear_flag(beacon, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(beacon, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(beacon, beacon_event, LV_EVENT_CLICKED, NULL);
    beacon_title = lv_label_create(beacon);
    lv_label_set_text(beacon_title, "Tempus");
    lv_obj_set_style_text_font(beacon_title, CHRONVS_FONT_48, 0);
    lv_obj_align(beacon_title, LV_ALIGN_CENTER, 0, -CHRONVS_PX(14));
    beacon_hint = lv_label_create(beacon);
    lv_label_set_text(beacon_hint, "Toque para parar");
    lv_obj_set_style_text_font(beacon_hint, CHRONVS_FONT_20, 0);
    lv_obj_align(beacon_hint, LV_ALIGN_CENTER, 0, CHRONVS_PX(46));
    beacon_lit = true;
    beacon_paint();
    beacon_timer = lv_timer_create(beacon_blink, BEACON_BLINK_MS, NULL);
    mark_activity();
    set_display_state(DISPLAY_ACTIVE);
    set_output_brightness(100);
    ESP_LOGI(TAG, "Find watch screen open");
}

void chronvs_system_ui_beacon(bool on) {
    if (on) beacon_open();
    else beacon_close();
}

bool chronvs_system_ui_beacon_active(void) { return beacon != NULL; }

static void torch_close(void) {
    if (!torch) return;
    lv_obj_del(torch);
    torch = NULL;
    mark_activity();
    if (display_state == DISPLAY_ACTIVE) set_output_brightness(active_output_brightness());
    ESP_LOGI(TAG, "Flashlight off");
}

static void torch_event(lv_event_t *event) {
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) torch_close();
}

static void torch_open(void) {
    if (torch) return;
    lv_indev_wait_release(lv_indev_get_act()); /* The opening tap does not close it. */
    torch = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(torch);
    lv_obj_set_size(torch, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_color(torch, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(torch, LV_OPA_COVER, 0);
    lv_obj_clear_flag(torch, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(torch, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(torch, torch_event, LV_EVENT_CLICKED, NULL);
    torch_tick = lv_tick_get();
    mark_activity();
    set_display_state(DISPLAY_ACTIVE);
    set_output_brightness(100);
    ESP_LOGI(TAG, "Flashlight on");
}

static void set_display_state(display_state_t state) {
    if (state == display_state && output_brightness != UINT8_MAX) return;
    display_state = state;

    if (state == DISPLAY_ACTIVE) {
        if (wake_guard) { lv_obj_del(wake_guard); wake_guard = NULL; }
        set_output_brightness(active_output_brightness());
        lv_timer_set_period(clock_animation_timer, CLOCK_REDRAW_PERIOD_MS);
        lv_timer_pause(clock_animation_timer);
        chronvs_watch_app_refresh();
    }
    else if (state == DISPLAY_DIMMED) {
        const uint8_t active = active_output_brightness();
        /* At 10% the usual dim level would be as bright: dim to the ECO one. */
        const uint8_t dim_limit = eco_enabled || active <= DIM_BRIGHTNESS ? ECO_DIM_BRIGHTNESS : DIM_BRIGHTNESS;
        const uint8_t dimmed = active < dim_limit ? active : dim_limit;
        set_output_brightness(dimmed);
        lv_timer_set_period(clock_animation_timer, CLOCK_REDRAW_PERIOD_MS);
        lv_timer_pause(clock_animation_timer);
    }
    else { /* DISPLAY_OFF */
        torch_close();
        beacon_close();
        if (!wake_guard) {
            wake_guard = lv_obj_create(lv_layer_top());
            lv_obj_remove_style_all(wake_guard);
            lv_obj_set_size(wake_guard, lv_pct(100), lv_pct(100));
            lv_obj_clear_flag(wake_guard, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_add_flag(wake_guard, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(wake_guard, wake_guard_event, LV_EVENT_PRESSED, NULL);
        }
        set_output_brightness(0);
        lv_timer_pause(clock_animation_timer);
    }

    ESP_LOGI(TAG, "Display %s", state == DISPLAY_ACTIVE ? "active" :
             state == DISPLAY_DIMMED ? "dimmed" : "off");
}

static void store_u8(const char *key, uint8_t value) {
    if (settings_storage == 0) return;
    esp_err_t result = nvs_set_u8(settings_storage, key, value);
    if (result == ESP_OK) result = nvs_commit(settings_storage);
    if (result != ESP_OK) {
        ESP_LOGW(TAG, "Could not save %s: %s", key, esp_err_to_name(result));
    }
}

static void load_settings(void) {
    esp_err_t result = nvs_flash_init();
    if (result != ESP_OK) {
        ESP_LOGW(TAG, "Settings storage unavailable: %s", esp_err_to_name(result));
        return;
    }

    result = nvs_open("chronvs", NVS_READWRITE, &settings_storage);
    if (result != ESP_OK) {
        settings_storage = 0;
        ESP_LOGW(TAG, "Could not open settings: %s", esp_err_to_name(result));
        return;
    }

    uint8_t value;
    if (nvs_get_u8(settings_storage, "brightness", &value) == ESP_OK &&
        value >= 10 && value <= 100) {
        selected_brightness = value;
    }
    if (nvs_get_u8(settings_storage, "power", &value) == ESP_OK &&
        value < sizeof(power_profiles) / sizeof(power_profiles[0])) {
        selected_profile = value;
    }
    if (nvs_get_u8(settings_storage, "eco", &value) == ESP_OK) {
        eco_enabled = value != 0;
    }
    if (nvs_get_u8(settings_storage, "light_mode", &value) == ESP_OK && value < LIGHT_MODE_COUNT) {
        lighting_mode = value;
        lighting_mode_saved = true;
    }
    nvs_handle_t compact_storage;
    if (nvs_open("chronvs_c3", NVS_READONLY, &compact_storage) == ESP_OK) {
        uint8_t compact;
        if (nvs_get_u8(compact_storage, "display", &compact) == ESP_OK) {
            const uint8_t modes[] = {LIGHT_35, LIGHT_50, LIGHT_75, LIGHT_100};
            if (!lighting_mode_saved) {
                lighting_mode = compact & 0x10 ? LIGHT_ECO : modes[compact & 3];
                lighting_mode_saved = true;
            }
            uint8_t profile = (compact >> 2) & 3;
            if (nvs_get_u8(settings_storage, "power", &value) != ESP_OK && profile < 3)
                selected_profile = profile;
        }
        nvs_close(compact_storage);
    }
}


static void weather_symbol_draw(lv_event_t *event) {
    lv_area_t bounds;
    lv_obj_get_coords(lv_event_get_target(event), &bounds);
    chronvs_ui_draw_weather_icon(lv_event_get_draw_ctx(event), &bounds,
                                 weather_snapshot.valid ? chronvs_weather_icon(weather_snapshot.weather_code)
                                                        : WEATHER_PARTLY_CLOUDY);
}

static void update_weather_cache(void) {
    if (!weather_label || display_state == DISPLAY_OFF) return;
    /* Init only restores NVS. Never request a fetch or consume the app's mailbox. */
    chronvs_weather_init();
    chronvs_weather_snapshot_t latest = {0};
    chronvs_weather_get_snapshot(&latest);
    if (latest.valid == weather_snapshot.valid &&
        (!latest.valid || (latest.temperature_c == weather_snapshot.temperature_c &&
                           latest.weather_code == weather_snapshot.weather_code))) return;
    weather_snapshot = latest;
    char text[16] = "--°";
    if (latest.valid) snprintf(text,sizeof(text),"%.0f°",latest.temperature_c);
    if (strcmp(lv_label_get_text(weather_label),text)) lv_label_set_text(weather_label,text);
    lv_obj_invalidate(weather_symbol);
}


static void update_brightness_label(void) {
    if (brightness_label == NULL) return;
    lv_label_set_text_fmt(brightness_label, "%u", selected_brightness);
}


static void update_brightness_control(void) {
    if (brightness_control == NULL) return;
    update_brightness_label();
}

static void update_battery_eco_button(void);

static void brightness_event(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);

    if (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING) {
        mark_activity();
    } else if (code == LV_EVENT_CLICKED && !menu_suppress_click && !wake_only_contact &&
               display_state == DISPLAY_ACTIVE) {
        select_lighting_mode(lighting_next_mode[lighting_mode]);
        set_output_brightness(active_output_brightness());
        update_brightness_control();
        update_battery_eco_button();
        store_u8("light_mode", lighting_mode);
        ++settings_serial;
        mark_activity();
    }
}

static void update_battery_eco_button(void) {
    if (battery_button == NULL || battery_eco_label == NULL) return;
    if (eco_enabled) lv_obj_add_state(battery_button, LV_STATE_CHECKED);
    else lv_obj_clear_state(battery_button, LV_STATE_CHECKED);
    lv_obj_set_style_text_color(battery_eco_label,
                                lv_color_hex(eco_enabled ? COLOR_PANEL : COLOR_TEXT), 0);
}

static void eco_event(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED || menu_suppress_click ||
        wake_only_contact || display_state != DISPLAY_ACTIVE) return;
    select_lighting_mode(eco_enabled ? LIGHT_35 : LIGHT_ECO);
    display_state = DISPLAY_ACTIVE;
    update_brightness_control();
    set_output_brightness(active_output_brightness());
    update_battery_eco_button();
    store_u8("light_mode", lighting_mode);
    ++settings_serial;
    mark_activity();
    ESP_LOGI(TAG, "Economy mode %s", eco_enabled ? "enabled" : "disabled");
}

static void profile_event(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED || menu_suppress_click) return;
    selected_profile = (uint8_t)((selected_profile + 1) %
        (sizeof(power_profiles) / sizeof(power_profiles[0])));
    lv_label_set_text(profile_label, power_profile_short_labels[selected_profile]);
    store_u8("power", selected_profile);
    ++settings_serial;
    mark_activity();
}

/* Light as the phone app shows it: 0 ECO, else the percentage. */
static uint8_t light_percent(void) {
    return lighting_mode == LIGHT_ECO ? 0 : lighting_mode == LIGHT_10 ? 10 : lighting_mode == LIGHT_35 ? 35 :
           lighting_mode == LIGHT_50 ? 50 : lighting_mode == LIGHT_75 ? 75 : 100;
}

uint32_t chronvs_system_ui_settings(uint8_t *light, uint8_t *power) {
    *light = light_percent();
    *power = selected_profile;
    return settings_serial;
}

void chronvs_system_ui_apply_settings(int light, int power) {
    bool changed = false;
    if (light >= 0 && light != light_percent()) {
        const uint8_t mode = light == 0 ? LIGHT_ECO : light == 10 ? LIGHT_10 : light == 35 ? LIGHT_35 :
                             light == 50 ? LIGHT_50 :
                             light == 75 ? LIGHT_75 : LIGHT_100;
        select_lighting_mode(mode);
        if (display_state == DISPLAY_ACTIVE) set_output_brightness(active_output_brightness());
        if (brightness_label) update_brightness_control();
        if (battery_button) update_battery_eco_button();
        store_u8("light_mode", lighting_mode);
        changed = true;
    }
    if (power >= 0 && power < (int)(sizeof(power_profiles) / sizeof(power_profiles[0])) &&
        power != selected_profile) {
        selected_profile = (uint8_t)power;
        if (profile_label) lv_label_set_text(profile_label, power_profile_short_labels[selected_profile]);
        store_u8("power", selected_profile);
        changed = true;
    }
    if (changed) ESP_LOGI(TAG, "Settings changed from the phone");
}

static uint8_t ringer_shown; /* chronvs_ringer_t drawn by draw_ringer. */

/* Phone circle: ringer symbol over the phone's battery, from the fork's
 * chronvs-phone line; "--" before the first one. */
static void update_phone_circle(void) {
    if (!phone_value || display_state == DISPLAY_OFF) return;
    chronvs_phone_status_t status;
    const bool known = chronvs_phone_status_get(&status);
    if (phone_drawn && known == phone_shown_known &&
        (!known || !memcmp(&status, &phone_shown, sizeof(status)))) return;
    phone_drawn = true;
    phone_shown = status;
    phone_shown_known = known;
    ringer_shown = known && status.ringer <= CHRONVS_RINGER_SILENT ? (uint8_t)status.ringer : 0;
    lv_obj_invalidate(phone_symbol);
    char text[12] = "--";
    if (known && status.battery >= 0)
        snprintf(text, sizeof(text), "%d%%%s", status.battery, status.charging ? "+" : "");
    lv_label_set_text(phone_value, text);
}

/* Tap: normal -> vibrate -> silent -> normal, applied by the phone at the
 * next connection (the queued command opens one). */
static void phone_event(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED || menu_suppress_click) return;
    chronvs_phone_status_t status;
    if (!chronvs_phone_status_get(&status)) return;
    const chronvs_ringer_t next = (chronvs_ringer_t)((status.ringer + 1) % 3);
    static const chronvs_phone_command_t commands[] = {
        CHRONVS_PHONE_RINGER_NORMAL, CHRONVS_PHONE_RINGER_VIBRATE, CHRONVS_PHONE_RINGER_SILENT,
    };
    if (!chronvs_c3_phone_send(commands[next])) return;
    chronvs_phone_status_set_ringer(next);
    update_phone_circle();
}

static void weather_event(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED || menu_suppress_click ||
        wake_only_contact || display_state != DISPLAY_ACTIVE) return;
    if (chronvs_app_open("weather")) animate_menu(false);
}

static void power_event(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED || menu_suppress_click ||
        wake_only_contact || display_state != DISPLAY_ACTIVE) return;
    chronvs_c3_power_menu_request();
}

static void torch_button_event(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED || menu_suppress_click ||
        wake_only_contact || display_state != DISPLAY_ACTIVE) return;
    animate_menu(false);
    torch_open();
}

/* Side slots of the outer ring: the most used apps (23/12/2026), with their
 * launcher icons. */
static const struct { uint8_t slot; const char *app; } ring_apps[] = {
    {CHRONVS_UI_RING_UPPER_LEFT, "music"},
    {CHRONVS_UI_RING_UPPER_RIGHT, "Relogio"},
    {CHRONVS_UI_RING_LOWER_LEFT, "notifications"},
    {CHRONVS_UI_RING_LOWER_RIGHT, "camera"},
};

static void ring_app_event(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED || menu_suppress_click ||
        wake_only_contact || display_state != DISPLAY_ACTIVE) return;
    const unsigned index = (unsigned)(uintptr_t)lv_event_get_user_data(event);
    if (chronvs_app_open(ring_apps[index].app)) animate_menu(false);
}

static void find_phone_event(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED || menu_suppress_click ||
        wake_only_contact || display_state != DISPLAY_ACTIVE) return;
    if (chronvs_app_open("find_phone")) animate_menu(false);
}

/* Panel symbols in the launcher icons' style (icon_draw.h, 44 px box):
 * the shape in the accent, one detail in the text colour (23/12/2026). */
static void draw_torch(const chronvs_icon_t *icon) {
    chronvs_icon_block(icon, 14, 15, 30, 21, 2, CHRONVS_UI_ACCENT);
    chronvs_icon_block(icon, 18, 21, 26, 38, 2, CHRONVS_UI_ACCENT);
    chronvs_icon_line(icon, 22, 10, 22, 5, CHRONVS_UI_TEXT);
    chronvs_icon_line(icon, 15, 11, 11, 7, CHRONVS_UI_TEXT);
    chronvs_icon_line(icon, 29, 11, 33, 7, CHRONVS_UI_TEXT);
}

static void draw_find_phone(const chronvs_icon_t *icon) {
    chronvs_icon_frame(icon, 14, 5, 30, 39, 4, CHRONVS_UI_ACCENT);
    chronvs_icon_line(icon, 19, 10, 25, 10, CHRONVS_UI_TEXT);
    chronvs_icon_dot(icon, 22, 33, 2, CHRONVS_UI_TEXT);
}

static void draw_power(const chronvs_icon_t *icon) {
    chronvs_icon_arc(icon, 22, 24, 13, 300, 240, CHRONVS_UI_ACCENT);
    chronvs_icon_line(icon, 22, 7, 22, 22, CHRONVS_UI_TEXT);
}

/* The phone's ringer: a speaker with sound waves, a vibrating phone, or the
 * speaker struck through (the bell stays with Notificações). */
static void draw_ringer(const chronvs_icon_t *icon) {
    if (ringer_shown == CHRONVS_RINGER_VIBRATE) {
        chronvs_icon_frame(icon, 15, 8, 29, 36, 3, CHRONVS_UI_ACCENT);
        chronvs_icon_line(icon, 9, 16, 9, 28, CHRONVS_UI_TEXT);
        chronvs_icon_line(icon, 35, 16, 35, 28, CHRONVS_UI_TEXT);
        return;
    }
    static const float cone[] = {14, 17, 24, 9, 24, 35, 14, 27};
    chronvs_icon_block(icon, 7, 17, 15, 27, 1, CHRONVS_UI_ACCENT);
    chronvs_icon_fill(icon, cone, 4, CHRONVS_UI_ACCENT);
    if (ringer_shown == CHRONVS_RINGER_SILENT) {
        chronvs_icon_line(icon, 7, 7, 37, 37, CHRONVS_UI_TEXT);
        return;
    }
    chronvs_icon_arc(icon, 25, 22, 6, 315, 45, CHRONVS_UI_TEXT);
    chronvs_icon_arc(icon, 25, 22, 12, 315, 45, CHRONVS_UI_TEXT);
}

/* An icon box of side reference px, centred dy below the middle of parent. */
static lv_obj_t *panel_icon(lv_obj_t *parent, int side, int dy) {
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_remove_style_all(box);
    lv_obj_set_size(box, CHRONVS_PX(side), CHRONVS_PX(side));
    lv_obj_align(box, LV_ALIGN_CENTER, 0, CHRONVS_PX(dy));
    lv_obj_clear_flag(box, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    return box;
}

static const chronvs_app_t *find_app(const char *id) {
    for (size_t j = 0; j < chronvs_app_count(); ++j)
        if (!strcmp(chronvs_app_at(j)->id, id)) return chronvs_app_at(j);
    return NULL;
}

static void settings_event(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED || menu_suppress_click ||
        wake_only_contact || display_state != DISPLAY_ACTIVE) return;
    if (chronvs_app_open("settings")) animate_menu(false);
}


static lv_obj_t *create_round_slot(lv_obj_t *parent, int16_t x, int16_t y,
                                   bool enabled) {
    lv_obj_t *button = lv_btn_create(parent);
    chronvs_ui_style_control(button, !enabled);
    lv_obj_set_size(button, CHRONVS_PX(CHRONVS_UI_CIRCLE_SIZE), CHRONVS_PX(CHRONVS_UI_CIRCLE_SIZE));
    lv_obj_align(button, LV_ALIGN_CENTER, CHRONVS_PX(x), CHRONVS_PX(y));

    if (!enabled) {
        lv_obj_clear_flag(button, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_bg_color(button, lv_color_hex(COLOR_PANEL), 0);
        lv_obj_set_style_border_color(button, lv_color_hex(CHRONVS_UI_OUTLINE), 0);
        lv_obj_set_style_border_width(button, CHRONVS_PX(2), 0);
    }
    return button;
}

static int16_t menu_height(void) {
    return (int16_t)lv_obj_get_height(settings_panel);
}

static int16_t clamp_menu_y(int32_t y) {
    const int16_t height = menu_height();
    if (y < -height) return -height;
    if (y > 0) return 0;
    return (int16_t)y;
}

static void menu_set_y(void *object, int32_t y) {
    lv_obj_t *panel = object;
    lv_obj_set_y(panel, (lv_coord_t)y);
    /* The glass already clips a fully open panel. An antialiased software
     * edge there would blend with the lighter watch underneath. */
    const lv_coord_t radius = y == 0 ? 0 : LV_RADIUS_CIRCLE;
    if (lv_obj_get_style_radius(panel, 0) != radius)
        lv_obj_set_style_radius(panel, radius, 0);
}

static void menu_animation_ready(lv_anim_t *animation) {
    lv_obj_t *panel = (lv_obj_t *)animation->var;
    if (menu_open) {
        menu_set_y(panel, 0);
        lv_obj_clear_flag(panel, LV_OBJ_FLAG_HIDDEN);
    }
    else {
        menu_set_y(panel, -menu_height());
        lv_obj_add_flag(panel, LV_OBJ_FLAG_HIDDEN);
        /* P6 reference: the candidate relies on LVGL's move/hide invalidation. */
        lv_obj_invalidate(clock_surface);
    }
}

static void set_menu_interactive(bool interactive) {
    lv_obj_t *objects[] = {
        settings_panel, brightness_control, profile_button,
        battery_button,
        phone_button,
        weather_button,
        settings_button, power_button,
    };
    for (size_t index = 0; index < sizeof(objects) / sizeof(objects[0]); ++index) {
        if (interactive) lv_obj_add_flag(objects[index], LV_OBJ_FLAG_CLICKABLE);
        else lv_obj_clear_flag(objects[index], LV_OBJ_FLAG_CLICKABLE);
    }
}

static void animate_menu(bool open) {
    const int16_t target_y = open ? 0 : -menu_height();
    menu_open = open;
    menu_dragging = false;

    if (open) {
        update_weather_cache();
        update_phone_circle();
        lv_obj_clear_flag(settings_panel, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(settings_panel);
    }
    set_menu_interactive(open);

    lv_anim_del(settings_panel, NULL);
    lv_obj_update_layout(settings_panel);
    lv_anim_t animation;
    lv_anim_init(&animation);
    lv_anim_set_var(&animation, settings_panel);
    lv_anim_set_exec_cb(&animation, menu_set_y);
    lv_anim_set_values(&animation, lv_obj_get_y(settings_panel), target_y);
    lv_anim_set_time(&animation, CHRONVS_UI_PANEL_SETTLE_MS);
    lv_anim_set_path_cb(&animation, CHRONVS_UI_PANEL_SETTLE_PATH);
    lv_anim_set_ready_cb(&animation, menu_animation_ready);
    lv_anim_start(&animation);
    mark_activity();
}

static void begin_menu_drag(bool opening) {
    if (opening) {
        update_weather_cache();
        update_phone_circle();
    }
    lv_anim_del(settings_panel, NULL);
    lv_obj_clear_flag(settings_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(settings_panel);
    if (opening) set_menu_interactive(false);
    last_menu_drag_tick = 0;
}

static void place_menu_at(int16_t y) {
    const uint32_t now = lv_tick_get();
    if (last_menu_drag_tick != 0 &&
        lv_tick_elaps(last_menu_drag_tick) < MENU_DRAG_FRAME_MS) {
        return;
    }
    last_menu_drag_tick = now;
    menu_set_y(settings_panel, clamp_menu_y(y));
}

static void place_app_preview_above(lv_coord_t y) {
    const uint32_t now = lv_tick_get();
    if (last_app_drag_tick != 0 &&
        lv_tick_elaps(last_app_drag_tick) < MENU_DRAG_FRAME_MS) {
        return;
    }
    last_app_drag_tick = now;
    chronvs_app_preview_y("apps", y);
}

static void menu_touch_event(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    lv_point_t point;
    if (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING) mark_activity();

    if (code == LV_EVENT_PRESSED && lv_anim_get(settings_panel, menu_set_y)) {
        mark_activity();
        lv_indev_t *input = lv_indev_get_act();
        if (input) lv_indev_wait_release(input);
        return;
    }

    /* LVGL retains the pressed target until release: brightness owns the contact. */

    if (code == LV_EVENT_PRESSED) {
        lv_indev_get_point(lv_indev_get_act(), &point);
        menu_gesture_start_y = point.y;
        menu_dragging = false;
        menu_suppress_click = false;
    }
    else if (code == LV_EVENT_PRESSING) {
        lv_indev_get_point(lv_indev_get_act(), &point);
        const int16_t distance = point.y - menu_gesture_start_y;
        if (distance < -MENU_DRAG_SLOP) {
            if (!menu_dragging) begin_menu_drag(false);
            menu_dragging = true;
            menu_suppress_click = true;
            place_menu_at(distance);
        }
    }
    else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        if (menu_dragging) {
            animate_menu(false);
        }
        else {
            mark_activity();
        }
    }
}


static void create_quick_settings(void) {
    lv_obj_t *screen = lv_scr_act();
    settings_panel = lv_obj_create(screen);
    const lv_coord_t width = lv_disp_get_hor_res(NULL);
    const lv_coord_t height = lv_disp_get_ver_res(NULL);
    lv_obj_set_size(settings_panel, width, height);
    lv_obj_set_pos(settings_panel, 0, -height);
    lv_obj_clear_flag(settings_panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(settings_panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(settings_panel, lv_color_hex(COLOR_PANEL), 0);
    lv_obj_set_style_bg_opa(settings_panel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(settings_panel, 0, 0);
    lv_obj_set_style_radius(settings_panel, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_clip_corner(settings_panel, true, 0);
    lv_obj_add_flag(settings_panel, LV_OBJ_FLAG_ADV_HITTEST);
    lv_obj_set_style_pad_all(settings_panel, 0, 0);
    lv_obj_add_event_cb(settings_panel, menu_touch_event, LV_EVENT_ALL, NULL);

    brightness_control = create_round_slot(settings_panel, chronvs_ui_hex_offsets[5].x,
                                            chronvs_ui_hex_offsets[5].y - 72, true);
    lv_obj_clear_flag(brightness_control, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(brightness_control, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_event_cb(brightness_control, brightness_event, LV_EVENT_ALL, NULL);

    brightness_symbol = create_quick_symbol(brightness_control);
    brightness_label = lv_label_create(brightness_control);
    lv_obj_set_style_text_font(brightness_label, CHRONVS_UI_CONTROL_FONT, 0);
    lv_obj_align(brightness_label, LV_ALIGN_CENTER, 0, CHRONVS_PX(13));
    update_brightness_label();

    profile_button = create_round_slot(settings_panel, chronvs_ui_hex_offsets[0].x,
                                        chronvs_ui_hex_offsets[0].y - 72, true);
    lv_obj_add_flag(profile_button, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_event_cb(profile_button, profile_event, LV_EVENT_CLICKED, NULL);

    profile_label = lv_label_create(profile_button);
    lv_label_set_text(profile_label, power_profile_short_labels[selected_profile]);
    lv_obj_set_style_text_font(profile_label, CHRONVS_FONT_24, 0);
    lv_obj_set_style_text_color(profile_label, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_center(profile_label);

    battery_button = create_round_slot(settings_panel, chronvs_ui_hex_offsets[1].x,
                                        chronvs_ui_hex_offsets[1].y - 72, true);
    lv_obj_add_flag(battery_button, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_event_cb(battery_button, eco_event, LV_EVENT_CLICKED, NULL);

    battery_eco_label = lv_label_create(battery_button);
    lv_label_set_text(battery_eco_label, "ECO");
    lv_obj_set_style_text_font(battery_eco_label, CHRONVS_UI_CONTROL_FONT, 0);
    lv_obj_center(battery_eco_label);
    update_battery_eco_button();
    update_brightness_control();

    phone_button = create_round_slot(settings_panel, chronvs_ui_hex_offsets[3].x,
                                     chronvs_ui_hex_offsets[3].y - 72, true);
    lv_obj_add_flag(phone_button, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_event_cb(phone_button, phone_event, LV_EVENT_CLICKED, NULL);
    phone_symbol = panel_icon(phone_button, 30, -13);
    chronvs_icon_bind(phone_symbol, draw_ringer);
    phone_value = lv_label_create(phone_button);
    lv_obj_set_style_text_font(phone_value, SHORTCUT_FONT, 0);
    lv_obj_set_style_text_color(phone_value, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_align(phone_value, LV_ALIGN_CENTER, 0, CHRONVS_PX(17));
    update_phone_circle();

    power_button = create_round_slot(settings_panel, chronvs_ui_hex_offsets[2].x,
                                     chronvs_ui_hex_offsets[2].y - 72, true);
    lv_obj_add_flag(power_button, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_event_cb(power_button, power_event, LV_EVENT_CLICKED, NULL);
    chronvs_icon_bind(panel_icon(power_button, 44, 0), draw_power);

    weather_button = create_round_slot(settings_panel, chronvs_ui_hex_offsets[4].x,
                                               chronvs_ui_hex_offsets[4].y - 72, true);
    lv_obj_add_flag(weather_button,LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_event_cb(weather_button,weather_event,LV_EVENT_CLICKED,NULL);
    weather_symbol = lv_obj_create(weather_button);
    lv_obj_remove_style_all(weather_symbol);
    lv_obj_set_size(weather_symbol, CHRONVS_PX(30), CHRONVS_PX(30));
    lv_obj_align(weather_symbol, LV_ALIGN_CENTER, 0, CHRONVS_PX(-12));
    lv_obj_clear_flag(weather_symbol,LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(weather_symbol,weather_symbol_draw,LV_EVENT_DRAW_MAIN,NULL);
    weather_label = lv_label_create(weather_button);
    lv_label_set_text(weather_label,"--°");
    lv_obj_set_style_text_font(weather_label,CHRONVS_UI_CONTROL_FONT,0);
    lv_obj_set_style_text_color(weather_label,lv_color_hex(COLOR_TEXT),0);
    lv_obj_align(weather_label, LV_ALIGN_CENTER, 0, CHRONVS_PX(17));

    settings_button = create_round_slot(settings_panel, chronvs_ui_hex_offsets[6].x,
                                        chronvs_ui_hex_offsets[6].y - 72, true);
    lv_obj_add_flag(settings_button, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_event_cb(settings_button, settings_event, LV_EVENT_CLICKED, NULL);
    /* The Ajustes app's own icon. */
    const chronvs_app_t *settings_app = find_app("settings");
    if (settings_app && settings_app->create_icon) settings_app->create_icon(panel_icon(settings_button, 44, 0));

    /* Outer ring of the honeycomb (control_style.h): flashlight above,
     * Localizar celular below, the most used apps on the sides. */
    for (unsigned i = 0; i < sizeof(ring_apps) / sizeof(ring_apps[0]); ++i) {
        const lv_point_t at = chronvs_ui_hex_ring_offsets[ring_apps[i].slot];
        const chronvs_app_t *app = find_app(ring_apps[i].app);
        lv_obj_t *button = create_round_slot(settings_panel, at.x, at.y, app != NULL);
        if (!app) continue; /* Left outlined if the app is missing. */
        lv_obj_add_flag(button, LV_OBJ_FLAG_EVENT_BUBBLE);
        lv_obj_add_event_cb(button, ring_app_event, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
        if (app->create_icon) app->create_icon(panel_icon(button, 44, 0));
    }
    for (unsigned i = 0; i < 2; ++i) {
        const lv_point_t at = chronvs_ui_hex_ring_offsets[i == 0 ? CHRONVS_UI_RING_TOP : CHRONVS_UI_RING_BOTTOM];
        lv_obj_t *button = create_round_slot(settings_panel, at.x, at.y, true);
        lv_obj_add_flag(button, LV_OBJ_FLAG_EVENT_BUBBLE);
        lv_obj_add_event_cb(button, i == 0 ? torch_button_event : find_phone_event, LV_EVENT_CLICKED, NULL);
        chronvs_icon_bind(panel_icon(button, 44, 0), i == 0 ? draw_torch : draw_find_phone);
    }

    lv_obj_add_flag(settings_panel, LV_OBJ_FLAG_HIDDEN);
}

static void clock_touch_event(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    lv_point_t point;

    if (code == LV_EVENT_PRESSING && touch_contact_active && !wake_only_contact) {
        mark_activity();
        lv_indev_get_point(lv_indev_get_act(), &point);
        const int dx = point.x - gesture_start_x;
        const int dy = point.y - gesture_start_y;
        if (dx > CLOCK_HOLD_SLOP || dx < -CLOCK_HOLD_SLOP ||
            dy > CLOCK_HOLD_SLOP || dy < -CLOCK_HOLD_SLOP ||
            app_swipe_dragging || menu_dragging || menu_open) {
            clock_hold_candidate = false;
            clock_hold_active = false;
            lv_timer_pause(clock_animation_timer);
        }
        if (clock_hold_candidate && !clock_hold_active &&
            lv_tick_elaps(clock_press_tick) >= CLOCK_HOLD_MS) {
            clock_hold_active = true;
            chronvs_watch_app_refresh();
            lv_timer_reset(clock_animation_timer);
            lv_timer_resume(clock_animation_timer);
        }
    }

    if (code == LV_EVENT_PRESSED) {
        if (chronvs_app_is_settling()) {
            mark_activity();
            lv_indev_t *input = lv_indev_get_act();
            if (input) lv_indev_wait_release(input);
            return;
        }
        if (touch_contact_active) return;
        touch_contact_active = true;
        wake_only_contact = display_state != DISPLAY_ACTIVE;
        menu_dragging = false;
        lv_indev_get_point(lv_indev_get_act(), &point);
        gesture_start_x = point.x;
        gesture_start_y = point.y;
        clock_swipe_candidate = !wake_only_contact;
        clock_side_swipe = false;
        clock_hold_candidate = !wake_only_contact && !menu_open;
        clock_hold_active = false;
        clock_press_tick = lv_tick_get();
        mark_activity();
        if (wake_only_contact) {
            mark_activity();
            set_display_state(DISPLAY_ACTIVE);
        }
    }
    else if (code == LV_EVENT_PRESSING && app_swipe_dragging) {
        lv_indev_get_point(lv_indev_get_act(), &point);
        int16_t distance = gesture_start_y - point.y;
        if (distance < 0) distance = 0;
        const int16_t height = lv_disp_get_ver_res(NULL);
        if (distance > height / APP_SWIPE_FOLLOW_GAIN) {
            distance = height / APP_SWIPE_FOLLOW_GAIN;
        }
        place_app_preview_above(height - distance * APP_SWIPE_FOLLOW_GAIN);
        mark_activity();
    }
    else if (code == LV_EVENT_PRESSING && clock_swipe_candidate) {
        lv_indev_get_point(lv_indev_get_act(), &point);
        const int16_t dx = point.x - gesture_start_x;
        const int16_t dy = point.y - gesture_start_y;
        if (dy < -MENU_DRAG_SLOP && -dy > (dx < 0 ? -dx : dx) + CHRONVS_PX(12)) {
            const int16_t height = lv_disp_get_ver_res(NULL);
            int16_t distance = -dy;
            if (distance > height / APP_SWIPE_FOLLOW_GAIN) {
                distance = height / APP_SWIPE_FOLLOW_GAIN;
            }
            last_app_drag_tick = 0;
            app_swipe_dragging = chronvs_app_preview_y(
                "apps", height - distance * APP_SWIPE_FOLLOW_GAIN);
            mark_activity();
        }
        else if (gesture_start_y <= MENU_EDGE_START_Y &&
                 dy > MENU_DRAG_SLOP && dx < dy + CHRONVS_PX(30) && dx > -dy - CHRONVS_PX(30)) {
            if (!menu_dragging) begin_menu_drag(true);
            menu_dragging = true;
            menu_open = true;
            place_menu_at(point.y * MENU_OPEN_FOLLOW_GAIN - menu_height());
            mark_activity();
        }
        else if (dx > CHRONVS_PX(45) || dx < -CHRONVS_PX(45)) {
            clock_swipe_candidate = false;
            clock_side_swipe = !menu_open && LV_ABS(dx) > LV_ABS(dy) + CHRONVS_PX(20);
        }
    }
    else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        lv_timer_pause(clock_animation_timer);
        clock_hold_candidate = false;
        clock_hold_active = false;
        if (app_swipe_dragging) {
            lv_indev_get_point(lv_indev_get_act(), &point);
            if (gesture_start_y - point.y >= APP_SWIPE_COMMIT_DISTANCE) {
                chronvs_app_settle_y("apps", 0, "apps", CHRONVS_UI_PANEL_SETTLE_MS,
                                     CHRONVS_UI_PANEL_SETTLE_PATH);
            }
            else {
                chronvs_app_settle_y("apps", lv_disp_get_ver_res(NULL), "watch",
                                     CHRONVS_UI_PANEL_SETTLE_MS, CHRONVS_UI_PANEL_SETTLE_PATH);
            }
            app_swipe_dragging = false;
        }
        else if (menu_dragging) {
            lv_indev_get_point(lv_indev_get_act(), &point);
            menu_set_y(settings_panel,
                         clamp_menu_y(point.y * MENU_OPEN_FOLLOW_GAIN -
                                      menu_height()));
            if (point.y >= MENU_OPEN_COMMIT_DISTANCE) {
                animate_menu(true);
            } else {
                animate_menu(false);
            }
        }
        else if (clock_side_swipe) {
            /* Quick screens, as on other watches: notifications from the
             * right (finger to the left), music from the left. Their back
             * gesture returns here. */
            lv_indev_get_point(lv_indev_get_act(), &point);
            const int dx = point.x - gesture_start_x, dy = point.y - gesture_start_y;
            const char *active = chronvs_app_active_id();
            if (!menu_open && active && !strcmp(active, "watch") &&
                LV_ABS(dx) > CHRONVS_PX(80) && LV_ABS(dx) > LV_ABS(dy) + CHRONVS_PX(20)) {
                chronvs_app_open_from(dx < 0 ? "notifications" : "music", "watch");
            }
            mark_activity();
        }
        else if (!wake_only_contact) {
            mark_activity();
        }
        clock_side_swipe = false;
        touch_contact_active = false;
        wake_only_contact = false;
        clock_swipe_candidate = false;
    }
}

#define NIGHT_DIM_AFTER_MS 8000
#define NIGHT_OFF_AFTER_MS 15000
static bool night_mode;

void chronvs_system_ui_set_night(bool night) { night_mode = night; }

static void power_timer_event(lv_timer_t *timer) {
    (void)timer;
    if (display_state != DISPLAY_OFF && !lv_obj_has_flag(settings_panel,LV_OBJ_FLAG_HIDDEN)) {
        update_weather_cache();
        update_phone_circle();
    }
    if (torch) {
        if (lv_tick_elaps(torch_tick) >= TORCH_MAX_MS) torch_close();
        else mark_activity();
        return;
    }
    if (beacon) {
        mark_activity(); /* Its end comes from phone_features.c. */
        return;
    }
    if (menu_open || menu_dragging) return;

    const uint32_t inactive_ms = lv_tick_elaps(last_activity_tick);
    const power_profile_t *profile = &power_profiles[selected_profile];
    uint32_t dim_after_ms = eco_enabled ? ECO_DIM_AFTER_MS : profile->dim_after_ms;
    uint32_t off_after_ms = eco_enabled ? ECO_OFF_AFTER_MS : profile->off_after_ms;
    if (night_mode) {
        if (dim_after_ms > NIGHT_DIM_AFTER_MS) dim_after_ms = NIGHT_DIM_AFTER_MS;
        if (off_after_ms > NIGHT_OFF_AFTER_MS) off_after_ms = NIGHT_OFF_AFTER_MS;
    }
    if (inactive_ms >= off_after_ms) {
        set_display_state(DISPLAY_OFF);
    }
    /* Only a lit display dims: one put to sleep early (a notification that
     * woke it, chronvs_system_ui_display_sleep) must stay off. */
    else if (inactive_ms >= dim_after_ms && display_state == DISPLAY_ACTIVE) {
        set_display_state(DISPLAY_DIMMED);
    }
}

void chronvs_system_ui_init(lv_obj_t *touch_surface,
                            lv_timer_t *animation_timer) {
    clock_surface = touch_surface;
    clock_animation_timer = animation_timer;
    load_settings();
    if (!lighting_mode_saved)
        lighting_mode = eco_enabled ? LIGHT_ECO : selected_brightness < 75 ? LIGHT_50 : LIGHT_100;
    select_lighting_mode(lighting_mode);
    last_activity_tick = lv_tick_get();
    create_quick_settings();

    lv_obj_add_flag(clock_surface, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(clock_surface, clock_touch_event, LV_EVENT_ALL, NULL);
    lv_timer_create(power_timer_event, POWER_TIMER_PERIOD_MS, NULL);
    /* After a sleep-schedule timer wake the night is not over (or an alarm
     * is near): keep the backlight off until a touch. */
    set_display_state(chronvs_c3_board_timer_wake() ? DISPLAY_OFF : DISPLAY_ACTIVE);

    ESP_LOGI(TAG, "Touch controls ready: brightness %u%%, %s",
             selected_brightness, power_profiles[selected_profile].label);
}

bool chronvs_system_ui_display_is_off(void) {
    return display_state == DISPLAY_OFF;
}
bool chronvs_system_ui_display_is_active(void) {
    return display_state == DISPLAY_ACTIVE;
}
void chronvs_system_ui_display_sleep(void) {
    if (!menu_open && !menu_dragging) set_display_state(DISPLAY_OFF);
}

#ifdef CHRONVS_PANEL_AUTOTEST
chronvs_ui_panel_probe_t chronvs_system_ui_panel_probe(void) {
    return (chronvs_ui_panel_probe_t){.y=lv_obj_get_y(settings_panel),
        .hidden=lv_obj_has_flag(settings_panel,LV_OBJ_FLAG_HIDDEN),.eco=eco_enabled,
        .brightness=selected_brightness,.profile=selected_profile};
}
#endif

void chronvs_system_ui_notify_activity(void) {
    mark_activity();
    if (display_state != DISPLAY_ACTIVE) set_display_state(DISPLAY_ACTIVE);
}

