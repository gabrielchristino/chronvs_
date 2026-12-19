#include "ui/system_ui.h"
#include "ui/circle_clip.h"
#include "ui/arc_clip.h"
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

#ifdef CHRONVS_COMPACT_C3
#include "c3/board.h"
#include "c3/power_menu.h"
#else
#include "Display_SPD2010.h"
#endif
#include "core/app_manager.h"
#include "apps/watch_app.h"
#include "platform/display_profile.h"
#include "ui/control_style.h"
#include "services/sound_service.h"
#include "services/weather_service.h"
#include "ui/weather_icon.h"

#if defined(CHRONVS_BRIGHTNESS_ARC_REFERENCE) || defined(CHRONVS_BRIGHTNESS_SLIDER_REFERENCE)
#define CHRONVS_BRIGHTNESS_CONTINUOUS_REFERENCE
#endif

/* PlatformIO debug flags otherwise leave this translation unit at -Og. */
#if defined(__GNUC__) && defined(CHRONVS_PANEL_CODE_O2)
#pragma GCC optimize ("O2")
#endif

#define COLOR_PANEL       0x26302B
#define COLOR_PANEL_EDGE  0x748173
#define COLOR_TEXT        0xF2F2E9
#define COLOR_TEXT_DIM    0xB7C0B5
#define COLOR_ACCENT      0xF2B84B
#ifdef CHRONVS_COMPACT_C3
#define SHORTCUT_FONT (CHRONVS_FONT_18)
#else
#define SHORTCUT_FONT (CHRONVS_FONT_12)
#endif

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
};

static const char *power_profile_short_labels[] = {"15s", "30s", "ON"};

static const char *TAG = "controls";
static lv_obj_t *clock_surface;
static lv_obj_t *settings_panel;
static lv_obj_t *brightness_label;
static lv_obj_t *profile_label;
static lv_obj_t *brightness_control;
#ifdef CHRONVS_PANEL_SELECTIVE_CLIP
static chronvs_circle_clip_t quick_circle_clip;
static chronvs_circle_clip_node_t quick_circle_nodes[9];
#endif
static lv_obj_t *profile_button;
static lv_obj_t *battery_button;
static lv_obj_t *app_launcher_button;
#ifdef CHRONVS_COMPACT_C3
static lv_obj_t *settings_button;
static lv_obj_t *power_button;
#else
static lv_obj_t *volume_button;
static lv_obj_t *volume_label;
static lv_obj_t *volume_icon;
#endif
static lv_obj_t *weather_label;
static lv_obj_t *weather_button;
static lv_obj_t *weather_symbol;
static chronvs_weather_snapshot_t weather_snapshot;
static lv_obj_t *battery_label;
static uint8_t battery_percent = 100;
static lv_obj_t *battery_eco_label;
#ifndef CHRONVS_BRIGHTNESS_CONTINUOUS_REFERENCE
static lv_obj_t *brightness_symbol;
static lv_obj_t *battery_symbol;

/* Small static symbols: no bitmap, animation or charge-level redraw. */
static void quick_symbol_draw(lv_event_t *event) {
    lv_obj_t *symbol = lv_event_get_target(event);
    lv_area_t bounds;
    lv_obj_get_coords(symbol, &bounds);
    lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(event);
    const lv_color_t color = lv_obj_get_style_text_color(symbol, LV_PART_MAIN);
    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.bg_color = rect.border_color = color;
    if (lv_event_get_user_data(event)) {
        rect.bg_opa = LV_OPA_TRANSP;
        rect.border_width = CHRONVS_PX(2);
        rect.radius = CHRONVS_PX(2);
        lv_area_t body = {bounds.x1+CHRONVS_PX(1),bounds.y1+CHRONVS_PX(6),bounds.x1+CHRONVS_PX(20),bounds.y1+CHRONVS_PX(17)};
        lv_draw_rect(ctx, &rect, &body);
        rect.bg_opa = LV_OPA_COVER;
        rect.border_width = 0;
        rect.radius = 1;
        lv_area_t tip = {bounds.x1+CHRONVS_PX(21),bounds.y1+CHRONVS_PX(9),bounds.x1+CHRONVS_PX(23),bounds.y1+CHRONVS_PX(14)};
        lv_draw_rect(ctx, &rect, &tip);
    } else {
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
}

static lv_obj_t *create_quick_symbol(lv_obj_t *parent, bool battery) {
    lv_obj_t *symbol = lv_obj_create(parent);
    lv_obj_remove_style_all(symbol);
    lv_obj_set_size(symbol, CHRONVS_PX(24), CHRONVS_PX(24));
    lv_obj_align(symbol, LV_ALIGN_CENTER, 0, CHRONVS_PX(-11));
    lv_obj_clear_flag(symbol, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(symbol, quick_symbol_draw, LV_EVENT_DRAW_MAIN,
                       battery ? (void *)1 : NULL);
    return symbol;
}
#endif
static lv_timer_t *clock_animation_timer;
static nvs_handle_t settings_storage;
static uint8_t selected_brightness = DEFAULT_BRIGHTNESS;
static uint8_t selected_profile;
static bool eco_enabled;
#ifndef CHRONVS_BRIGHTNESS_CONTINUOUS_REFERENCE
/* Keep persisted IDs: 100% was already stored as 2. */
enum { LIGHT_ECO, LIGHT_50, LIGHT_100, LIGHT_75, LIGHT_35, LIGHT_MODE_COUNT };
static const uint8_t lighting_next_mode[LIGHT_MODE_COUNT] = {
    [LIGHT_ECO] = LIGHT_50, [LIGHT_50] = LIGHT_75,
    [LIGHT_75] = LIGHT_100, [LIGHT_100] = LIGHT_35, [LIGHT_35] = LIGHT_50,
};
static uint8_t lighting_mode = LIGHT_50;
static bool lighting_mode_saved;

static void select_lighting_mode(uint8_t mode) {
    lighting_mode = mode;
    eco_enabled = mode == LIGHT_ECO;
    selected_brightness = (eco_enabled || mode == LIGHT_35) ? ECO_MAX_BRIGHTNESS :
                          mode == LIGHT_50 ? 50 : mode == LIGHT_75 ? 75 : 100;
}
#endif
static uint8_t output_brightness = UINT8_MAX;
static display_state_t display_state = DISPLAY_ACTIVE;
static uint32_t last_activity_tick;
static bool wake_only_contact;
static bool touch_contact_active;
static bool menu_open;
static bool menu_dragging;
static bool menu_suppress_click;
static bool clock_swipe_candidate;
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

static lv_obj_t *wake_guard;
static void wake_guard_event(lv_event_t *event) {
    (void)event;
    lv_indev_wait_release(lv_indev_get_act());
    chronvs_system_ui_notify_activity();
}

static void set_output_brightness(uint8_t brightness) {
    if (brightness == output_brightness) return;
    output_brightness = brightness;
#ifdef CHRONVS_COMPACT_C3
    chronvs_c3_backlight(brightness);
#else
    LCD_Backlight = brightness;
    Set_Backlight(brightness);
#endif
}

static uint8_t active_output_brightness(void) {
    return eco_enabled && selected_brightness > ECO_MAX_BRIGHTNESS
               ? ECO_MAX_BRIGHTNESS : selected_brightness;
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
        const uint8_t dim_limit = eco_enabled ? ECO_DIM_BRIGHTNESS : DIM_BRIGHTNESS;
        const uint8_t active = active_output_brightness();
        const uint8_t dimmed = active < dim_limit ? active : dim_limit;
        set_output_brightness(dimmed);
        lv_timer_set_period(clock_animation_timer, CLOCK_REDRAW_PERIOD_MS);
        lv_timer_pause(clock_animation_timer);
    }
    else { /* DISPLAY_OFF */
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
#ifndef CHRONVS_COMPACT_C3
    if (result == ESP_ERR_NVS_NO_FREE_PAGES || result == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        if (nvs_flash_erase() == ESP_OK) result = nvs_flash_init();
    }
#endif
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
#ifndef CHRONVS_BRIGHTNESS_CONTINUOUS_REFERENCE
    if (nvs_get_u8(settings_storage, "light_mode", &value) == ESP_OK && value < LIGHT_MODE_COUNT) {
        lighting_mode = value;
        lighting_mode_saved = true;
    }
#endif
#ifndef CHRONVS_COMPACT_C3
    if (nvs_get_u8(settings_storage, "volume", &value) == ESP_OK &&
        value <= CHRONVS_SOUND_MAX_VOLUME) chronvs_sound_set_volume(value);
#else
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
#endif
}

#ifndef CHRONVS_COMPACT_C3
static void update_volume(void) {
    const uint8_t level = chronvs_sound_volume();
    lv_label_set_text_fmt(volume_label, "%u", level);
    lv_label_set_text(volume_icon, level == 0 ? LV_SYMBOL_MUTE : LV_SYMBOL_VOLUME_MAX);
}
#endif

static void weather_symbol_draw(lv_event_t *event) {
    if (!weather_snapshot.valid) return;
    lv_area_t bounds;
    lv_obj_get_coords(lv_event_get_target(event), &bounds);
    chronvs_ui_draw_weather_icon(lv_event_get_draw_ctx(event), &bounds,
                                 chronvs_weather_icon(weather_snapshot.weather_code));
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
    char text[16] = "CLIMA";
    if (latest.valid) snprintf(text,sizeof(text),"%.0f°",latest.temperature_c);
    if (strcmp(lv_label_get_text(weather_label),text)) lv_label_set_text(weather_label,text);
    lv_obj_set_style_text_font(weather_label,
        latest.valid ? CHRONVS_UI_CONTROL_FONT : SHORTCUT_FONT,0);
    lv_obj_align(weather_label, LV_ALIGN_CENTER, 0, CHRONVS_PX(latest.valid ? 17 : 0));
    if (latest.valid) lv_obj_clear_flag(weather_symbol,LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(weather_symbol,LV_OBJ_FLAG_HIDDEN);
    lv_obj_invalidate(weather_symbol);
}

#ifndef CHRONVS_COMPACT_C3
static void volume_event(lv_event_t *event) {
    (void)event;
    if (menu_suppress_click || wake_only_contact || display_state != DISPLAY_ACTIVE) return;
    chronvs_system_ui_notify_activity();
    const uint8_t level = (chronvs_sound_volume() + 1) % (CHRONVS_SOUND_MAX_VOLUME + 1);
    chronvs_sound_set_volume(level);
    chronvs_sound_preview();
    update_volume();
    store_u8("volume", level);
}
#endif

static void update_brightness_label(void) {
    if (brightness_label == NULL) return;
#ifdef CHRONVS_BRIGHTNESS_CONTINUOUS_REFERENCE
    lv_label_set_text_fmt(brightness_label, "BRILHO  %u%%",
                          active_output_brightness());
#else
    lv_label_set_text_fmt(brightness_label, "%u", selected_brightness);
#endif
}

#ifdef CHRONVS_BRIGHTNESS_CONTINUOUS_REFERENCE
static int brightness_value(void) {
#ifdef CHRONVS_BRIGHTNESS_ARC_REFERENCE
    return lv_arc_get_value(brightness_control);
#else
    return lv_slider_get_value(brightness_control);
#endif
}

static void brightness_set_value(int value) {
#ifdef CHRONVS_BRIGHTNESS_ARC_REFERENCE
    lv_arc_set_value(brightness_control, value);
#else
    lv_slider_set_value(brightness_control, value, LV_ANIM_OFF);
#endif
}
#endif

static void update_brightness_control(void) {
    if (brightness_control == NULL) return;
#ifdef CHRONVS_BRIGHTNESS_CONTINUOUS_REFERENCE
    brightness_set_value(active_output_brightness());
#endif
    update_brightness_label();
}

static void update_battery_eco_button(void);

static void brightness_event(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);

#ifdef CHRONVS_BRIGHTNESS_CONTINUOUS_REFERENCE
    if (code == LV_EVENT_VALUE_CHANGED) {
        selected_brightness = (uint8_t)brightness_value();
        display_state = DISPLAY_ACTIVE;
        set_output_brightness(active_output_brightness());
        if (eco_enabled && selected_brightness > ECO_MAX_BRIGHTNESS) {
            brightness_set_value(ECO_MAX_BRIGHTNESS);
        }
        update_brightness_label();
        mark_activity();
    }
    else if (code == LV_EVENT_RELEASED) {
        store_u8("brightness", selected_brightness);
    }
#else
    if (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING) {
        mark_activity();
    } else if (code == LV_EVENT_CLICKED && !menu_suppress_click && !wake_only_contact &&
               display_state == DISPLAY_ACTIVE) {
        select_lighting_mode(lighting_next_mode[lighting_mode]);
        set_output_brightness(active_output_brightness());
        update_brightness_control();
        update_battery_eco_button();
        store_u8("light_mode", lighting_mode);
        mark_activity();
    }
#endif
}

static void update_battery_eco_button(void) {
    if (battery_button == NULL || battery_eco_label == NULL) return;
#ifdef CHRONVS_COMPACT_C3
    if (eco_enabled) lv_obj_add_state(battery_button, LV_STATE_CHECKED);
    else lv_obj_clear_state(battery_button, LV_STATE_CHECKED);
    lv_obj_set_style_text_color(battery_eco_label,
                                lv_color_hex(eco_enabled ? COLOR_PANEL : COLOR_TEXT), 0);
    return;
#endif
#ifdef CHRONVS_BRIGHTNESS_CONTINUOUS_REFERENCE
    lv_obj_set_style_bg_color(battery_button,
        lv_color_hex(eco_enabled ? COLOR_PANEL_EDGE : COLOR_PANEL), 0);
    lv_obj_set_style_border_color(battery_button,
        lv_color_hex(eco_enabled ? COLOR_ACCENT : COLOR_PANEL_EDGE), 0);
#else
    if (eco_enabled) lv_obj_add_state(battery_button, LV_STATE_CHECKED);
    else lv_obj_clear_state(battery_button, LV_STATE_CHECKED);
    lv_obj_align(battery_symbol, LV_ALIGN_CENTER, 0, CHRONVS_PX(eco_enabled ? -18 : -11));
    lv_obj_align(battery_label, LV_ALIGN_CENTER, 0, CHRONVS_PX(eco_enabled ? 2 : 13));
    lv_obj_set_style_text_color(battery_label, lv_color_hex(eco_enabled ? COLOR_PANEL :
        battery_percent <= 15 ? 0xE47470 : battery_percent <= 35 ? COLOR_ACCENT : COLOR_TEXT), 0);
#endif
    lv_label_set_text(battery_eco_label, eco_enabled ? "ECO" : "");
}

static void eco_event(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED || menu_suppress_click ||
        wake_only_contact || display_state != DISPLAY_ACTIVE) return;
#ifdef CHRONVS_BRIGHTNESS_CONTINUOUS_REFERENCE
    eco_enabled = !eco_enabled;
#else
    select_lighting_mode(eco_enabled ? LIGHT_35 : LIGHT_ECO);
#endif
    display_state = DISPLAY_ACTIVE;
    update_brightness_control();
    set_output_brightness(active_output_brightness());
    update_battery_eco_button();
#ifdef CHRONVS_BRIGHTNESS_CONTINUOUS_REFERENCE
    store_u8("eco", eco_enabled ? 1 : 0);
#else
    store_u8("light_mode", lighting_mode);
#endif
    mark_activity();
    ESP_LOGI(TAG, "Economy mode %s", eco_enabled ? "enabled" : "disabled");
}

static void profile_event(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED || menu_suppress_click) return;
    selected_profile = (uint8_t)((selected_profile + 1) %
        (sizeof(power_profiles) / sizeof(power_profiles[0])));
    lv_label_set_text(profile_label, power_profile_short_labels[selected_profile]);
    store_u8("power", selected_profile);
    mark_activity();
}

static void app_launcher_event(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED || menu_suppress_click) return;
    if (chronvs_app_open("apps")) animate_menu(false);
}

static void weather_event(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED || menu_suppress_click ||
        wake_only_contact || display_state != DISPLAY_ACTIVE) return;
    if (chronvs_app_open("weather")) animate_menu(false);
}

#ifdef CHRONVS_COMPACT_C3
static void power_event(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED || menu_suppress_click ||
        wake_only_contact || display_state != DISPLAY_ACTIVE) return;
    chronvs_c3_power_menu_request();
}

static void settings_event(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED || menu_suppress_click ||
        wake_only_contact || display_state != DISPLAY_ACTIVE) return;
    if (chronvs_app_open("settings")) animate_menu(false);
}

#endif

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
#ifdef CHRONVS_COMPACT_C3
    /* The glass already clips a fully open panel. An antialiased software
     * edge there would blend with the lighter watch underneath. */
    const lv_coord_t radius = y == 0 ? 0 : LV_RADIUS_CIRCLE;
    if (lv_obj_get_style_radius(panel, 0) != radius)
        lv_obj_set_style_radius(panel, radius, 0);
#endif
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
#ifndef CHRONVS_PANEL_NO_CLOSE_REDRAW
        /* P6 reference: the candidate relies on LVGL's move/hide invalidation. */
        lv_obj_invalidate(clock_surface);
#endif
    }
}

static void set_menu_interactive(bool interactive) {
    lv_obj_t *objects[] = {
        settings_panel, brightness_control, profile_button,
        battery_button,
        app_launcher_button,
        weather_button,
#ifdef CHRONVS_COMPACT_C3
        settings_button, power_button,
#else
        volume_button,
#endif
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
    if (opening) update_weather_cache();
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
#ifdef CHRONVS_BRIGHTNESS_CONTINUOUS_REFERENCE
    if (lv_event_get_target(event) == brightness_control) {
        if (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING ||
            code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
            mark_activity();
        }
        return;
    }
#endif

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

#ifdef CHRONVS_PANEL_NO_CONTENT
static void omit_panel_labels(lv_obj_t *tree) {
    if (lv_obj_check_type(tree, &lv_label_class))
        lv_obj_set_style_opa_layered(tree, LV_OPA_TRANSP, 0);
    for (uint32_t i = 0; i < lv_obj_get_child_cnt(tree); ++i)
        omit_panel_labels(lv_obj_get_child(tree, i));
}
#endif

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

#ifdef CHRONVS_BRIGHTNESS_ARC_REFERENCE
    brightness_control = lv_arc_create(settings_panel);
    lv_obj_set_size(brightness_control, width - 24, height - 24);
    lv_obj_center(brightness_control);
    lv_obj_add_flag(brightness_control, LV_OBJ_FLAG_ADV_HITTEST | LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_arc_set_range(brightness_control, 10, 100);
    lv_arc_set_bg_angles(brightness_control, 135, 45);
    chronvs_ui_style_arc(brightness_control);
    chronvs_ui_arc_clip_bind(brightness_control);
#elif defined(CHRONVS_BRIGHTNESS_SLIDER_REFERENCE)
    brightness_control = lv_slider_create(settings_panel);
    chronvs_ui_style_slider(brightness_control);
    lv_obj_set_size(brightness_control, 170, 6);
    lv_obj_align(brightness_control, LV_ALIGN_TOP_MID, 0, CHRONVS_PX(70));
    lv_obj_set_ext_click_area(brightness_control, 17);
    lv_obj_add_flag(brightness_control, LV_OBJ_FLAG_EVENT_BUBBLE | LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_clear_flag(brightness_control, LV_OBJ_FLAG_SCROLLABLE);
    lv_slider_set_range(brightness_control, 10, 100);
#else
    brightness_control = create_round_slot(settings_panel, chronvs_ui_hex_offsets[5].x,
                                            chronvs_ui_hex_offsets[5].y - 72, true);
    lv_obj_clear_flag(brightness_control, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(brightness_control, LV_OBJ_FLAG_EVENT_BUBBLE);
#endif
#ifdef CHRONVS_BRIGHTNESS_CONTINUOUS_REFERENCE
    brightness_set_value(selected_brightness);
#endif
    lv_obj_add_event_cb(brightness_control, brightness_event, LV_EVENT_ALL, NULL);

#ifdef CHRONVS_BRIGHTNESS_CONTINUOUS_REFERENCE
    brightness_label = lv_label_create(settings_panel);
#ifdef CHRONVS_BRIGHTNESS_ARC_REFERENCE
    lv_obj_set_style_text_font(brightness_label, CHRONVS_FONT_18, 0);
    lv_obj_align(brightness_label, LV_ALIGN_TOP_MID, 0, CHRONVS_PX(48));
#else
    lv_obj_set_style_text_font(brightness_label, CHRONVS_FONT_12, 0);
    lv_obj_align(brightness_label, LV_ALIGN_TOP_MID, 0, CHRONVS_PX(36));
#endif
    lv_obj_set_style_text_color(brightness_label, lv_color_hex(COLOR_ACCENT), 0);
#else
    brightness_symbol = create_quick_symbol(brightness_control, false);
    brightness_label = lv_label_create(brightness_control);
#ifdef CHRONVS_COMPACT_C3
    lv_obj_set_style_text_font(brightness_label, CHRONVS_UI_CONTROL_FONT, 0);
#endif
    lv_obj_align(brightness_label, LV_ALIGN_CENTER, 0, CHRONVS_PX(13));
#endif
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

#ifdef CHRONVS_COMPACT_C3
    battery_eco_label = lv_label_create(battery_button);
    lv_label_set_text(battery_eco_label, "ECO");
    lv_obj_set_style_text_font(battery_eco_label, CHRONVS_UI_CONTROL_FONT, 0);
    lv_obj_center(battery_eco_label);
#else
#ifndef CHRONVS_BRIGHTNESS_CONTINUOUS_REFERENCE
    battery_symbol = create_quick_symbol(battery_button, true);
#endif
    battery_label = lv_label_create(battery_button);
    lv_label_set_text(battery_label, "--%");
    lv_obj_set_style_text_font(battery_label, CHRONVS_FONT_18, 0);
#ifdef CHRONVS_BRIGHTNESS_CONTINUOUS_REFERENCE
    lv_obj_set_style_text_color(battery_label, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_align(battery_label, LV_ALIGN_CENTER, 0, CHRONVS_PX(-8));
#endif

    battery_eco_label = lv_label_create(battery_button);
    lv_obj_set_style_text_font(battery_eco_label, CHRONVS_FONT_12, 0);
#ifdef CHRONVS_BRIGHTNESS_CONTINUOUS_REFERENCE
    lv_obj_set_style_text_color(battery_eco_label, lv_color_hex(COLOR_ACCENT), 0);
#endif
    lv_obj_align(battery_eco_label, LV_ALIGN_CENTER, 0,
#ifdef CHRONVS_BRIGHTNESS_CONTINUOUS_REFERENCE
                 16);
#else
                 21);
#endif
#endif
    update_battery_eco_button();
    update_brightness_control();

    app_launcher_button = create_round_slot(settings_panel, chronvs_ui_hex_offsets[3].x,
                                             chronvs_ui_hex_offsets[3].y - 72, true);
    lv_obj_add_flag(app_launcher_button, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_event_cb(app_launcher_button, app_launcher_event, LV_EVENT_CLICKED, NULL);
    lv_obj_t *app_launcher_label = lv_label_create(app_launcher_button);
    lv_label_set_text(app_launcher_label, "APPS");
    lv_obj_set_style_text_font(app_launcher_label, SHORTCUT_FONT, 0);
    lv_obj_set_style_text_color(app_launcher_label, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_center(app_launcher_label);

#ifdef CHRONVS_COMPACT_C3
    power_button = create_round_slot(settings_panel, chronvs_ui_hex_offsets[2].x,
                                     chronvs_ui_hex_offsets[2].y - 72, true);
    lv_obj_add_flag(power_button, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_event_cb(power_button, power_event, LV_EVENT_CLICKED, NULL);
    lv_obj_t *power_icon = lv_label_create(power_button);
    lv_label_set_text(power_icon, LV_SYMBOL_POWER);
    lv_obj_set_style_text_font(power_icon, CHRONVS_FONT_24, 0);
    lv_obj_set_style_text_color(power_icon, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_center(power_icon);
#else
    volume_button = create_round_slot(settings_panel, chronvs_ui_hex_offsets[2].x,
                                     chronvs_ui_hex_offsets[2].y - 72, true);
    lv_obj_add_flag(volume_button, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_event_cb(volume_button, volume_event, LV_EVENT_CLICKED, NULL);
    volume_icon = lv_label_create(volume_button);
    lv_obj_set_style_text_font(volume_icon, CHRONVS_FONT_18, 0);
    lv_obj_align(volume_icon, LV_ALIGN_CENTER, 0, CHRONVS_PX(-11));
    volume_label = lv_label_create(volume_button);
    lv_obj_set_style_text_font(volume_label, CHRONVS_FONT_18, 0);
    lv_obj_align(volume_label, LV_ALIGN_CENTER, 0, CHRONVS_PX(13));
    update_volume();
#endif

    weather_button = create_round_slot(settings_panel, chronvs_ui_hex_offsets[4].x,
                                               chronvs_ui_hex_offsets[4].y - 72, false);
    lv_obj_add_flag(weather_button,LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_event_cb(weather_button,weather_event,LV_EVENT_CLICKED,NULL);
    weather_symbol = lv_obj_create(weather_button);
    lv_obj_remove_style_all(weather_symbol);
    lv_obj_set_size(weather_symbol, CHRONVS_PX(30), CHRONVS_PX(30));
    lv_obj_align(weather_symbol, LV_ALIGN_CENTER, 0, CHRONVS_PX(-12));
    lv_obj_clear_flag(weather_symbol,LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(weather_symbol,LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(weather_symbol,weather_symbol_draw,LV_EVENT_DRAW_MAIN,NULL);
    weather_label = lv_label_create(weather_button);
    lv_label_set_text(weather_label,"CLIMA");
    lv_obj_set_style_text_font(weather_label,SHORTCUT_FONT,0);
    lv_obj_set_style_text_color(weather_label,lv_color_hex(COLOR_TEXT),0);
    lv_obj_center(weather_label);

#ifndef CHRONVS_COMPACT_C3
    static const uint8_t placeholder_indices[] = {
#ifdef CHRONVS_BRIGHTNESS_CONTINUOUS_REFERENCE
        5,
#endif
        6,
    };
    for (size_t index = 0;
         index < sizeof(placeholder_indices) / sizeof(placeholder_indices[0]);
         ++index) {
        create_round_slot(settings_panel,
                          chronvs_ui_hex_offsets[placeholder_indices[index]].x,
                          chronvs_ui_hex_offsets[placeholder_indices[index]].y - 72, false);
    }
#else
    settings_button = create_round_slot(settings_panel, chronvs_ui_hex_offsets[6].x,
                                        chronvs_ui_hex_offsets[6].y - 72, true);
    lv_obj_add_flag(settings_button, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_event_cb(settings_button, settings_event, LV_EVENT_CLICKED, NULL);
    lv_obj_t *settings_glyph = lv_label_create(settings_button);
    lv_label_set_text(settings_glyph, LV_SYMBOL_SETTINGS);
    lv_obj_set_style_text_font(settings_glyph, CHRONVS_FONT_24, 0);
    lv_obj_set_style_text_color(settings_glyph, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_center(settings_glyph);
#endif

#ifdef CHRONVS_PANEL_NO_CONTENT
    omit_panel_labels(settings_panel);
#endif
#if defined(CHRONVS_PANEL_NO_CONTENT) || defined(CHRONVS_PANEL_NO_ICONS)
    lv_obj_set_style_opa_layered(weather_symbol, LV_OPA_TRANSP, 0);
#endif
#ifdef CHRONVS_PANEL_NO_ICONS
    lv_obj_set_style_opa_layered(volume_icon, LV_OPA_TRANSP, 0);
#ifndef CHRONVS_BRIGHTNESS_CONTINUOUS_REFERENCE
    lv_obj_add_flag(brightness_symbol, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(battery_symbol, LV_OBJ_FLAG_HIDDEN);
#endif
#endif
#ifdef CHRONVS_PANEL_SELECTIVE_CLIP
    chronvs_circle_clip_init(&quick_circle_clip, settings_panel);
    LV_ASSERT(lv_obj_get_child_cnt(settings_panel) <= 9);
    for (uint32_t i = 0; i < lv_obj_get_child_cnt(settings_panel); ++i)
        chronvs_circle_clip_bind(&quick_circle_clip, lv_obj_get_child(settings_panel, i),
                                &quick_circle_nodes[i], false);
#endif
    CHRONVS_PANEL_PROFILE_BIND(settings_panel, QUICK);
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
        else if (!wake_only_contact) {
            mark_activity();
        }
        touch_contact_active = false;
        wake_only_contact = false;
        clock_swipe_candidate = false;
    }
}

static void power_timer_event(lv_timer_t *timer) {
    (void)timer;
    if (display_state != DISPLAY_OFF && !lv_obj_has_flag(settings_panel,LV_OBJ_FLAG_HIDDEN))
        update_weather_cache();
    if (menu_open || menu_dragging) return;

    const uint32_t inactive_ms = lv_tick_elaps(last_activity_tick);
    const power_profile_t *profile = &power_profiles[selected_profile];
    const uint32_t dim_after_ms = eco_enabled ? ECO_DIM_AFTER_MS : profile->dim_after_ms;
    const uint32_t off_after_ms = eco_enabled ? ECO_OFF_AFTER_MS : profile->off_after_ms;
    if (inactive_ms >= off_after_ms) {
        set_display_state(DISPLAY_OFF);
    }
    else if (inactive_ms >= dim_after_ms) {
        set_display_state(DISPLAY_DIMMED);
    }
}

void chronvs_system_ui_init(lv_obj_t *touch_surface,
                            lv_timer_t *animation_timer) {
    clock_surface = touch_surface;
    clock_animation_timer = animation_timer;
    load_settings();
#ifndef CHRONVS_BRIGHTNESS_CONTINUOUS_REFERENCE
    if (!lighting_mode_saved)
        lighting_mode = eco_enabled ? LIGHT_ECO : selected_brightness < 75 ? LIGHT_50 : LIGHT_100;
    select_lighting_mode(lighting_mode);
#endif
    last_activity_tick = lv_tick_get();
    create_quick_settings();

    lv_obj_add_flag(clock_surface, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(clock_surface, clock_touch_event, LV_EVENT_ALL, NULL);
    lv_timer_create(power_timer_event, POWER_TIMER_PERIOD_MS, NULL);
    set_display_state(DISPLAY_ACTIVE);

    ESP_LOGI(TAG, "Touch controls ready: brightness %u%%, %s",
             selected_brightness, power_profiles[selected_profile].label);
}

bool chronvs_system_ui_display_is_off(void) {
    return display_state == DISPLAY_OFF;
}
#ifdef CHRONVS_COMPACT_C3
bool chronvs_system_ui_display_is_active(void) {
    return display_state == DISPLAY_ACTIVE;
}
void chronvs_system_ui_display_sleep(void) {
    if (!menu_open && !menu_dragging) set_display_state(DISPLAY_OFF);
}
#endif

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

void chronvs_system_ui_set_battery(uint8_t percent, float voltage) {
    if (battery_label == NULL) return;
    if (percent > 100) percent = 100;
    battery_percent = percent;
    lv_label_set_text_fmt(battery_label, "%u%%", percent);
#ifdef CHRONVS_BRIGHTNESS_CONTINUOUS_REFERENCE
    lv_obj_set_style_text_color(battery_label,
        lv_color_hex(percent <= 15 ? 0xE47470 :
                     percent <= 35 ? COLOR_ACCENT : COLOR_TEXT), 0);
#else
    update_battery_eco_button();
#endif
    ESP_LOGI(TAG, "Battery %.2f V (%u%%)", voltage, percent);
}
