/* Ajustes (C3): a list in the launcher style (ui/arc_list.h) whose rows show
 * their current value: manual date and time (one field at a time, swipe to
 * change field), "Hora pelo celular" with its sync status, Localizar celular
 * and the running firmware. New settings are new rows. */
#include <stdio.h>
#include <string.h>

#include "apps/app_catalog.h"
#include "c3/phone_ota.h"
#include "c3/phone_time.h"
#include "c3/time.h"
#include "core/calendar.h"
#include "services/Relogio_service.h"
#include "ui/Notas_font.h"
#include "ui/Relogio_widgets.h"
#include "ui/app_input.h"
#include "ui/arc_list.h"
#include "ui/icon_draw.h"
#include <math.h>

enum { ROW_TIME, ROW_PHONE, ROW_FIND, ROW_FIRMWARE };

static chronvs_time_t setting;
static unsigned field;
static lv_obj_t *menu_page, *time_page, *about_page;
static lv_obj_t *field_name, *field_value;
static lv_obj_t *time_row, *phone_row, *check_status;
static chronvs_arc_list_t arc;
static lv_timer_t *refresh_timer;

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

/* Row details follow the clock and the Bluetooth sync; cheap when unchanged. */
static void refresh(lv_timer_t *timer) {
    (void)timer;
    char text[24];
    chronvs_time_t now;
    if (chronvs_Relogio_time(&now))
        snprintf(text, sizeof(text), "%02u/%02u  %02u:%02u", now.day, now.month, now.hour, now.minute);
    else
        snprintf(text, sizeof(text), "Hora por acertar");
    chronvs_arc_list_set_detail(time_row, text);
    /* At most 17 characters: longer details end in "..." on the arc list. */
    static const char *const messages[] = {
        [CHRONVS_PHONE_IDLE] = "Sincronizar agora",
        [CHRONVS_PHONE_WAITING] = "Ligando o rádio...",
        [CHRONVS_PHONE_SEARCHING] = "Procurando...",
        [CHRONVS_PHONE_CONNECTED] = "Recebendo a hora",
        [CHRONVS_PHONE_SYNCED] = "Hora sincronizada",
        [CHRONVS_PHONE_EXPIRED] = "Tempo esgotado",
        [CHRONVS_PHONE_ERROR] = "Falhou",
    };
    chronvs_arc_list_set_detail(phone_row, messages[chronvs_c3_phone_time_status()]);
    static const char *const checks[] = {
        [CHRONVS_OTA_CHECK_IDLE] = "Atualiza pelo Gadgetbridge",
        [CHRONVS_OTA_CHECK_CONNECTING] = "Conectando ao celular...",
        [CHRONVS_OTA_CHECK_ASKED] = "Procurando...",
        [CHRONVS_OTA_CHECK_CHECKING] = "Procurando...",
        [CHRONVS_OTA_CHECK_LATEST] = "Já está atualizado",
        [CHRONVS_OTA_CHECK_ROLLED] = "A versão nova falhou antes",
        [CHRONVS_OTA_CHECK_OFFLINE] = "Celular sem internet",
        [CHRONVS_OTA_CHECK_FAILED] = "Falha ao baixar",
        [CHRONVS_OTA_CHECK_SENDING] = "Baixando a versão nova...",
        [CHRONVS_OTA_CHECK_NO_ANSWER] = "O app não respondeu",
    };
    const char *check = checks[chronvs_phone_ota_check_state()];
    if (strcmp(lv_label_get_text(check_status), check)) lv_label_set_text(check_status, check);
}

static void show_page(lv_obj_t *page) {
    lv_obj_t *const pages[] = {menu_page, time_page, about_page};
    for (unsigned i = 0; i < sizeof(pages) / sizeof(pages[0]); ++i) {
        if (pages[i] == page) lv_obj_clear_flag(pages[i], LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(pages[i], LV_OBJ_FLAG_HIDDEN);
    }
}

static void show_settings(void) {
    show_page(menu_page);
    refresh(NULL);
    lv_timer_resume(refresh_timer);
}

static void hide_settings(void) {
    chronvs_c3_phone_time_cancel();
    chronvs_phone_ota_check_cancel();
    lv_timer_pause(refresh_timer);
}

static void settings_back(void) { chronvs_app_open("apps"); }

static void show_time(void) {
    hide_settings();
    if (!chronvs_Relogio_time(&setting))
        setting = (chronvs_time_t){.year = 26, .month = 12, .day = 1};
    field = 0;
    update_field();
    show_page(time_page);
}

static chronvs_ui_app_input_t menu_input;

static void row_clicked(lv_event_t *event) {
    if (menu_input.consumed) return; /* The back swipe ended on a row. */
    switch ((intptr_t)lv_event_get_user_data(event)) {
        case ROW_TIME: show_time(); break;
        case ROW_PHONE:
            chronvs_c3_phone_time_start();
            refresh(NULL);
            break;
        case ROW_FIND: chronvs_app_open("find_phone"); break;
        case ROW_FIRMWARE:
            chronvs_c3_phone_time_cancel();
            show_page(about_page); /* The timer keeps the check status current. */
            break;
    }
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
static void about_back(void) {
    chronvs_phone_ota_check_cancel();
    show_settings();
}

static chronvs_ui_app_input_t about_input = {.back = about_back};

static void check_update(lv_event_t *event) {
    (void)event;
    chronvs_phone_ota_check_start();
    refresh(NULL);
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

/* "Dec 22 2026" (__DATE__ of the build) as 22/12/2026. */
static void build_date(const char *date, char *out, size_t size) {
    static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    char name[4] = {0};
    unsigned day = 0, year = 0;
    const char *found = sscanf(date, "%3s %u %u", name, &day, &year) == 3 ? strstr(months, name) : NULL;
    if (found && (found - months) % 3 == 0)
        snprintf(out, size, "%02u/%02u/%u", day, (unsigned)((found - months) / 3 + 1), year);
    else
        snprintf(out, size, "%s", date);
}

static lv_obj_t *create_about(lv_obj_t *parent) {
    chronvs_phone_ota_about_t about;
    chronvs_phone_ota_about(&about);
    lv_obj_t *page = lv_obj_create(parent);
    chronvs_Relogio_surface(page);
    lv_obj_t *title = chronvs_Relogio_label(page, "Firmware", 74, &chronvs_Notas_font);
    lv_obj_set_style_text_color(title, lv_color_hex(CHRONVS_UI_ACCENT), 0);
    chronvs_Relogio_text(page, about.version, 112, 300, CHRONVS_FONT_24, LV_LABEL_LONG_WRAP);
    char date[16], text[48];
    build_date(about.date, date, sizeof(date));
    snprintf(text, sizeof(text), "Compilado em %s, %.5s, %s", date, about.time, about.partition);
    lv_obj_t *build = chronvs_Relogio_text(page, text, 178, 300, &chronvs_Notas_font, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_color(build, lv_color_hex(CHRONVS_UI_TEXT_DIM), 0);
    chronvs_Relogio_action(page, "Atualizar", 0, 262, CHRONVS_UI_ACTION_WIDTH, false, check_update, 0);
    check_status = chronvs_Relogio_text(page, "", 318, 300, &chronvs_Notas_font, LV_LABEL_LONG_WRAP);
    chronvs_ui_app_input_bind(page, &about_input);
    return page;
}

static lv_obj_t *create_settings(lv_obj_t *parent) {
    lv_obj_t *root = lv_obj_create(parent);
    chronvs_Relogio_surface(root);
    menu_page = lv_obj_create(root);
    chronvs_Relogio_surface(menu_page);
    lv_obj_t *list = chronvs_arc_list_create(&arc, menu_page);
    chronvs_phone_ota_about_t about;
    chronvs_phone_ota_about(&about);
    time_row = chronvs_arc_list_add(&arc, LV_SYMBOL_EDIT, "Data e hora", "", false, row_clicked, ROW_TIME);
    phone_row = chronvs_arc_list_add(&arc, LV_SYMBOL_REFRESH, "Hora pelo celular", "", false, row_clicked,
                                     ROW_PHONE);
    chronvs_arc_list_add(&arc, LV_SYMBOL_BELL, "Localizar celular", "Tocar no celular", false, row_clicked,
                         ROW_FIND);
    chronvs_arc_list_add(&arc, LV_SYMBOL_DOWNLOAD, "Firmware", about.version, false, row_clicked, ROW_FIRMWARE);
    chronvs_arc_list_finish(&arc);
    chronvs_ui_app_input_bind(list, &menu_input);
    refresh_timer = lv_timer_create(refresh, 250, NULL);
    lv_timer_pause(refresh_timer);
    time_page = create_time(root);
    about_page = create_about(root);
    show_page(menu_page);
    return root;
}

/* Gear: a ring with eight teeth around a light hub. */
static void draw_settings_icon(const chronvs_icon_t *icon) {
    for (int i = 0; i < 8; ++i) {
        const float angle = (float)i * 0.785398f, c = cosf(angle), s = sinf(angle);
        chronvs_icon_bar(icon, 22 + 10 * c, 22 + 10 * s, 22 + 14 * c, 22 + 14 * s, CHRONVS_PX(6), CHRONVS_UI_ACCENT);
    }
    chronvs_icon_arc(icon, 22, 22, 9.5f, 0, 360, CHRONVS_UI_ACCENT);
    chronvs_icon_arc(icon, 22, 22, 3.5f, 0, 360, CHRONVS_UI_TEXT);
}

static void settings_icon(lv_obj_t *parent) { chronvs_icon_bind(parent, draw_settings_icon); }

static const chronvs_app_t settings_app = {
    .id = "settings", .name = "Ajustes", .launcher_visible = true, .create_icon = settings_icon,
    .create = create_settings, .on_show = show_settings, .on_hide = hide_settings,
};
CHRONVS_REGISTER_APP(settings_app)
