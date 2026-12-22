/* Ajustes (C3): manual date and time (one field at a time, swipe to change
 * field), "Hora pelo celular" with its sync status, and the entry to
 * Localizar celular. */
#include "apps/app_catalog.h"
#include "c3/phone_time.h"
#include "c3/time.h"
#include "core/calendar.h"
#include "services/Relogio_service.h"
#include "ui/Notas_font.h"
#include "ui/Relogio_widgets.h"
#include "ui/app_input.h"

static chronvs_time_t setting;
static unsigned field;
static lv_obj_t *menu_page, *time_page, *time_summary;
static lv_obj_t *field_name, *field_value;
static lv_obj_t *phone_status;
static lv_timer_t *phone_timer;
static chronvs_phone_time_status_t shown_phone_status;

static void update_field(void) {
    static const char *const names[] = {"Hora", "Minutos", "Dia", "Mês", "Ano"};
    const unsigned values[] = {setting.hour, setting.minute, setting.day, setting.month,
                               2000U + setting.year};
    lv_label_set_text(field_name, names[field]);
    lv_label_set_text_fmt(field_value, "%02u", values[field]);
}

static void edit_field(lv_event_t *event) {
    const int step = (intptr_t)lv_event_get_user_data(event);
    const int max_day = chronvs_calendar_days(2000 + setting.year, setting.month);
    switch (field) {
        case 0: setting.hour = ((int)setting.hour + step + 24) % 24; break;
        case 1: setting.minute = ((int)setting.minute + step + 60) % 60; break;
        case 2: setting.day = 1 + ((int)setting.day - 1 + step + max_day) % max_day; break;
        case 3: setting.month = 1 + ((int)setting.month - 1 + step + 12) % 12; break;
        case 4: setting.year = ((int)setting.year + step + 100) % 100; break;
    }
    const int days = chronvs_calendar_days(2000 + setting.year, setting.month);
    if (setting.day > days) setting.day = days;
    update_field();
}

static void settings_back(void) { chronvs_app_open("apps"); }

static void update_time_summary(void) {
    chronvs_time_t now;
    if (chronvs_Relogio_time(&now)) {
        lv_label_set_text_fmt(time_summary, "%02u/%02u/%04u  %02u:%02u",
                              now.day, now.month, 2000U + now.year, now.hour, now.minute);
    } else {
        lv_label_set_text(time_summary, "Hora por acertar");
    }
}

static void update_phone_status(lv_timer_t *timer) {
    (void)timer;
    const chronvs_phone_time_status_t status = chronvs_c3_phone_time_status();
    if (status == shown_phone_status) return;
    shown_phone_status = status;
    static const char *const messages[] = {
        [CHRONVS_PHONE_IDLE] = "",
        [CHRONVS_PHONE_WAITING] = "Preparando Bluetooth...",
        [CHRONVS_PHONE_SEARCHING] = "Bangle.js Chronvs",
        [CHRONVS_PHONE_CONNECTED] = "Aguardando a hora...",
        [CHRONVS_PHONE_SYNCED] = "Hora sincronizada",
        [CHRONVS_PHONE_EXPIRED] = "Tempo esgotado",
        [CHRONVS_PHONE_ERROR] = "Falha na sincronização",
    };
    lv_label_set_text(phone_status, messages[status]);
    if (status == CHRONVS_PHONE_SYNCED) update_time_summary();
}

static void show_settings(void) {
    lv_obj_add_flag(time_page, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(menu_page, LV_OBJ_FLAG_HIDDEN);
    update_time_summary();
    update_phone_status(NULL);
    lv_timer_resume(phone_timer);
}

static void hide_settings(void) {
    chronvs_c3_phone_time_cancel();
    lv_timer_pause(phone_timer);
}

static void sync_phone(lv_event_t *event) {
    (void)event;
    chronvs_c3_phone_time_start();
    update_phone_status(NULL);
}

static void open_find_phone(lv_event_t *event) {
    (void)event;
    chronvs_app_open("find_phone");
}

static void time_step(int direction) {
    field = ((int)field + direction + 5) % 5;
    update_field();
}

static void time_save(lv_event_t *event) {
    (void)event;
    if (chronvs_c3_time_set(&setting)) show_settings();
    else lv_label_set_text(field_name, "Falha ao salvar");
}

static chronvs_ui_app_input_t menu_input = {.back = settings_back};
static chronvs_ui_app_input_t time_input = {.back = show_settings, .vertical = time_step};

static void show_time(lv_event_t *event) {
    (void)event;
    hide_settings();
    if (!chronvs_Relogio_time(&setting))
        setting = (chronvs_time_t){.year = 26, .month = 12, .day = 1};
    field = 0;
    update_field();
    lv_obj_add_flag(menu_page, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(time_page, LV_OBJ_FLAG_HIDDEN);
}

static lv_obj_t *create_time(lv_obj_t *parent) {
    lv_obj_t *page = lv_obj_create(parent);
    chronvs_Relogio_surface(page);
    field_name = chronvs_Relogio_label(page, "", 95, &chronvs_Notas_font);
    field_value = chronvs_Relogio_label(page, "", 168, CHRONVS_FONT_48);
    chronvs_Relogio_label(page, "Deslize para mudar campo", 236, CHRONVS_FONT_18);
    lv_obj_t *minus = chronvs_Relogio_action(page, "-", -112, 166, 76, true, edit_field, -1);
    lv_obj_t *plus = chronvs_Relogio_action(page, "+", 112, 166, 76, true, edit_field, 1);
    lv_obj_add_event_cb(minus, edit_field, LV_EVENT_LONG_PRESSED_REPEAT, (void *)(intptr_t)-1);
    lv_obj_add_event_cb(plus, edit_field, LV_EVENT_LONG_PRESSED_REPEAT, (void *)(intptr_t)1);
    chronvs_Relogio_action(page, "Salvar", 0, 289, CHRONVS_UI_ACTION_WIDTH, false, time_save, 0);
    chronvs_ui_app_input_bind(page, &time_input);
    return page;
}

static lv_obj_t *create_settings(lv_obj_t *parent) {
    lv_obj_t *root = lv_obj_create(parent);
    chronvs_Relogio_surface(root);
    menu_page = lv_obj_create(root);
    chronvs_Relogio_surface(menu_page);
    time_summary = chronvs_Relogio_label(menu_page, "", 68, &chronvs_Notas_font);
    chronvs_Relogio_action(menu_page, "Data e hora", 0, 108, 222, false, show_time, 0);
    chronvs_Relogio_action(menu_page, "Hora pelo celular", 0, 175, 222, true, sync_phone, 0);
    chronvs_Relogio_action(menu_page, "Localizar celular", 0, 242, 222, true, open_find_phone, 0);
    phone_status = chronvs_Relogio_label(menu_page, "", 313, &chronvs_Notas_font);
    phone_timer = lv_timer_create(update_phone_status, 250, NULL);
    lv_timer_pause(phone_timer);
    chronvs_ui_app_input_bind(menu_page, &menu_input);
    time_page = create_time(root);
    lv_obj_add_flag(time_page, LV_OBJ_FLAG_HIDDEN);
    return root;
}

static void settings_icon(lv_obj_t *parent) {
    lv_obj_t *gear = lv_label_create(parent);
    lv_label_set_text(gear, LV_SYMBOL_SETTINGS);
    lv_obj_set_style_text_font(gear, CHRONVS_FONT_24, 0);
    lv_obj_set_style_text_color(gear, lv_color_hex(CHRONVS_UI_ACCENT), 0);
    lv_obj_center(gear);
}

static const chronvs_app_t settings_app = {
    .id = "settings", .name = "Ajustes", .launcher_visible = true, .create_icon = settings_icon,
    .create = create_settings, .on_show = show_settings, .on_hide = hide_settings,
};
CHRONVS_REGISTER_APP(settings_app)
