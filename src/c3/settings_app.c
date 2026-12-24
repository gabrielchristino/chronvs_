/* Ajustes (C3): a list in the launcher style (ui/arc_list.h) whose rows show
 * their current value: manual date and time and the sleep schedule (one value
 * per step on the shared "-"/"+" picker, ui/time_picker.h, swipe up for the next
 * step and down for the previous one, then a review with the action),
 * "Hora pelo celular" with its sync status, Localizar celular and
 * the running firmware, and Desligar. New settings are new rows. */
#include <stdio.h>
#include <string.h>

#include "apps/app_catalog.h"
#include "c3/phone_ota.h"
#include "c3/phone_time.h"
#include "c3/power_menu.h"
#include "c3/sleep_schedule.h"
#include "c3/time.h"
#include "core/calendar.h"
#include "services/Relogio_service.h"
#include "ui/Notas_font.h"
#include "ui/Relogio_widgets.h"
#include "ui/app_input.h"
#include "ui/arc_list.h"
#include "ui/icon_draw.h"
#include "ui/time_picker.h"
#include <math.h>

enum { ROW_TIME, ROW_SLEEP, ROW_LINK, ROW_PHONE, ROW_FIND, ROW_FIRMWARE, ROW_POWER };

static chronvs_time_t setting;
/* The editor: date and time (steps hour, minute, day, month, year, review) or
 * the sleep schedule (bedtime hour and minute, wake-up hour and minute,
 * review). Its page is rebuilt on every step. */
static bool editing_sleep;
static int step;
static chronvs_sleep_plan_t sleep_setting;
static chronvs_time_picker_t picker;
static lv_obj_t *sleep_row, *edit_status;
static lv_obj_t *menu_page, *time_page, *about_page, *link_page;
static lv_obj_t *link_row, *time_row, *phone_row, *check_status;
static chronvs_arc_list_t arc;
static lv_timer_t *refresh_timer;

/* Ajustes > Conexao: one pill per mode, the one in use filled, and what it
 * means below (sleep_plan.h). */
static const char *const link_titles[] = {"Sempre", "A cada 2 min", "Ao ligar a tela"};
static const char *const link_notes[] = {"Avisos na hora", "Avisos com atraso de até 2 min",
                                         "Avisos só ao tocar; pode exigir o botão para ligar"};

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
    const chronvs_sleep_plan_t sleep = chronvs_sleep_get();
    if (sleep.enabled)
        snprintf(text, sizeof(text), "%02u:%02u às %02u:%02u", sleep.start / 60, sleep.start % 60,
                 sleep.end / 60, sleep.end % 60);
    else snprintf(text, sizeof(text), "Desligado");
    chronvs_arc_list_set_detail(sleep_row, text);
    chronvs_arc_list_set_detail(link_row, link_titles[chronvs_link_mode()]);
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
    lv_obj_t *const pages[] = {menu_page, time_page, about_page, link_page};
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

static void rebuild_editor(void);
static void rebuild_link(const char *error);

static void show_editor(bool sleep) {
    editing_sleep = sleep;
    step = 0;
    if (sleep) sleep_setting = chronvs_sleep_get();
    rebuild_editor();
    show_page(time_page);
}

static void show_time(void) {
    hide_settings();
    if (!chronvs_Relogio_time(&setting))
        setting = (chronvs_time_t){.year = 26, .month = 12, .day = 1};
    show_editor(false);
}

static chronvs_ui_app_input_t menu_input;

static void row_clicked(lv_event_t *event) {
    if (menu_input.consumed) return; /* The back swipe ended on a row. */
    switch ((intptr_t)lv_event_get_user_data(event)) {
        case ROW_TIME: show_time(); break;
        case ROW_SLEEP: hide_settings(); show_editor(true); break;
        case ROW_LINK:
            hide_settings();
            rebuild_link(NULL);
            show_page(link_page);
            break;
        case ROW_PHONE:
            chronvs_c3_phone_time_start();
            refresh(NULL);
            break;
        case ROW_FIND: chronvs_app_open("find_phone"); break;
        case ROW_POWER: chronvs_c3_power_menu_request(); break;
        case ROW_FIRMWARE:
            chronvs_c3_phone_time_cancel();
            show_page(about_page); /* The timer keeps the check status current. */
            break;
    }
}

/* Keeps the value of the step being left. */
static void store_step(void) {
    if (!picker.value) return;
    const int value = chronvs_time_picker_value(&picker);
    if (editing_sleep) {
        uint16_t *at = step < 2 ? &sleep_setting.start : &sleep_setting.end;
        if (step % 2 == 0) *at = (uint16_t)(value * 60 + *at % 60);
        else *at = (uint16_t)(*at / 60 * 60 + value);
        return;
    }
    switch (step) {
        case 0: setting.hour = value; break;
        case 1: setting.minute = value; break;
        case 2: setting.day = value; break;
        case 3: setting.month = value; break;
        case 4: setting.year = value - 2000; break;
    }
    const int days = chronvs_calendar_days(2000 + setting.year, setting.month);
    if (setting.day > days) setting.day = days;
}

static void leave_editor(void) {
    picker.value = NULL;
    show_settings();
}

/* Up: next step; down or back: previous step, the list from the first. */
static void editor_step(int direction) {
    const int review = editing_sleep ? 4 : 5;
    if (direction > 0 && step == review) return;
    store_step();
    step += direction > 0 ? 1 : -1;
    if (step < 0) leave_editor();
    else rebuild_editor();
}

static void editor_back(void) { editor_step(-1); }

/* Ativar/Salvar (user data 1) and Desligar (0). */
static void sleep_save(lv_event_t *event) {
    sleep_setting.enabled = (intptr_t)lv_event_get_user_data(event) != 0;
    if (sleep_setting.enabled && sleep_setting.start == sleep_setting.end) {
        lv_label_set_text(edit_status, "Dormir e acordar iguais");
        return;
    }
    if (chronvs_sleep_set(&sleep_setting)) leave_editor();
    else lv_label_set_text(edit_status, "Falha ao salvar");
}

static void time_save(lv_event_t *event) {
    (void)event;
    if (chronvs_c3_time_set(&setting)) leave_editor();
    else lv_label_set_text(edit_status, "Falha ao salvar");
}

static chronvs_ui_app_input_t menu_input = {.back = settings_back};
static chronvs_ui_app_input_t time_input = {.back = editor_back, .vertical = editor_step};
static void about_back(void) {
    chronvs_phone_ota_check_cancel();
    show_settings();
}

static chronvs_ui_app_input_t about_input = {.back = about_back};

static chronvs_ui_app_input_t link_input = {.back = show_settings};

static void link_rebuild_async(void *error) { rebuild_link(error); }

static void link_clicked(lv_event_t *event) {
    if (link_input.consumed) return;
    const bool saved = chronvs_link_mode_set((chronvs_link_mode_t)(intptr_t)lv_event_get_user_data(event));
    /* Not from the event of a pill the rebuild deletes. */
    lv_async_call(link_rebuild_async, saved ? NULL : "Falha ao salvar");
}

static void rebuild_link(const char *error) {
    lv_obj_clean(link_page);
    const chronvs_link_mode_t mode = chronvs_link_mode();
    lv_obj_t *title = chronvs_Relogio_label(link_page, "Conexão", 50, &chronvs_Notas_font);
    lv_obj_set_style_text_color(title, lv_color_hex(CHRONVS_UI_ACCENT), 0);
    for (int i = 0; i < CHRONVS_LINK_COUNT; ++i)
        chronvs_Relogio_action(link_page, link_titles[i], 0, 92 + 64 * i, 250, i != (int)mode, link_clicked, i);
    lv_obj_t *note = chronvs_Relogio_text(link_page, error ? error : link_notes[mode], 292, 260,
                                          &chronvs_Notas_font, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_color(note, lv_color_hex(CHRONVS_UI_TEXT_DIM), 0);
    for (unsigned i = 0; i < lv_obj_get_child_cnt(link_page); ++i)
        chronvs_ui_app_input_bind(lv_obj_get_child(link_page, i), &link_input);
}

static void check_update(lv_event_t *event) {
    (void)event;
    chronvs_phone_ota_check_start();
    refresh(NULL);
}

static void rebuild_editor(void) {
    lv_obj_clean(time_page);
    picker.value = edit_status = NULL;
    char text[24];
    if (editing_sleep && step < 4) {
        static const char *const titles[] = {"Hora de dormir", "Minuto de dormir", "Hora de acordar",
                                             "Minuto de acordar"};
        const unsigned at = step < 2 ? sleep_setting.start : sleep_setting.end;
        picker.hour = at / 60;
        picker.minute = at % 60;
        chronvs_time_picker_create(&picker, time_page, titles[step],
                                   step % 2 ? CHRONVS_PICK_MINUTE : CHRONVS_PICK_HOUR, 0, step % 2 ? 59 : 23,
                                   step % 2 ? at % 60 : at / 60);
    } else if (!editing_sleep && step < 5) {
        static const char *const titles[] = {"Escolha a hora", "Escolha o minuto", "Escolha o dia", "Escolha o mês", "Escolha o ano"};
        picker.hour = setting.hour;
        picker.minute = setting.minute;
        const int days = chronvs_calendar_days(2000 + setting.year, setting.month);
        const int min[] = {0, 0, 1, 1, 2024}, max[] = {23, 59, days, 12, 2099};
        const int value[] = {setting.hour, setting.minute, setting.day, setting.month, 2000 + setting.year};
        const chronvs_pick_part_t part = step == 0 ? CHRONVS_PICK_HOUR
                                       : step == 1 ? CHRONVS_PICK_MINUTE : CHRONVS_PICK_NUMBER;
        chronvs_time_picker_create(&picker, time_page, titles[step], part, min[step], max[step],
                                   value[step] < min[step] ? min[step] : value[step]);
    } else if (editing_sleep) {
        lv_obj_t *title = chronvs_Relogio_label(time_page, "Sono", 44, &chronvs_Notas_font);
        lv_obj_set_style_text_color(title, lv_color_hex(CHRONVS_UI_ACCENT), 0);
        snprintf(text, sizeof(text), "%02u:%02u", sleep_setting.start / 60, sleep_setting.start % 60);
        chronvs_Relogio_label(time_page, text, 110, CHRONVS_FONT_48);
        chronvs_Relogio_label(time_page, "até", 166, &chronvs_Notas_font);
        snprintf(text, sizeof(text), "%02u:%02u", sleep_setting.end / 60, sleep_setting.end % 60);
        chronvs_Relogio_label(time_page, text, 196, CHRONVS_FONT_48);
        if (chronvs_sleep_get().enabled) {
            chronvs_Relogio_action(time_page, "Desligar", -66, 289, CHRONVS_UI_PAIR_WIDTH, true, sleep_save, 0);
            chronvs_Relogio_action(time_page, "Salvar", 66, 289, CHRONVS_UI_PAIR_WIDTH, false, sleep_save, 1);
        } else {
            chronvs_Relogio_action(time_page, "Ativar", 0, 289, CHRONVS_UI_ACTION_WIDTH, false, sleep_save, 1);
        }
    } else {
        lv_obj_t *title = chronvs_Relogio_label(time_page, "Data e hora", 44, &chronvs_Notas_font);
        lv_obj_set_style_text_color(title, lv_color_hex(CHRONVS_UI_ACCENT), 0);
        snprintf(text, sizeof(text), "%02u/%02u/%u", setting.day, setting.month, 2000U + setting.year);
        chronvs_Relogio_label(time_page, text, 120, CHRONVS_FONT_24);
        snprintf(text, sizeof(text), "%02u:%02u", setting.hour, setting.minute);
        chronvs_Relogio_label(time_page, text, 170, CHRONVS_FONT_48);
        chronvs_Relogio_action(time_page, "Salvar", 0, 289, CHRONVS_UI_ACTION_WIDTH, false, time_save, 0);
    }
    edit_status = chronvs_Relogio_label(time_page, "", 250, &chronvs_Notas_font);
    /* Each child once; the "-"/"+" circles take the swipes too. */
    for (unsigned i = 0; i < lv_obj_get_child_cnt(time_page); ++i) {
        lv_obj_t *child = lv_obj_get_child(time_page, i);
        chronvs_ui_app_input_bind(child, &time_input);
    }
}

static lv_obj_t *create_link(lv_obj_t *parent) {
    lv_obj_t *page = lv_obj_create(parent);
    chronvs_Relogio_surface(page);
    lv_obj_add_flag(page, LV_OBJ_FLAG_CLICKABLE);
    chronvs_ui_app_input_bind(page, &link_input);
    return page;
}

static lv_obj_t *create_time(lv_obj_t *parent) {
    lv_obj_t *page = lv_obj_create(parent);
    chronvs_Relogio_surface(page);
    lv_obj_add_flag(page, LV_OBJ_FLAG_CLICKABLE);
    chronvs_ui_app_input_bind(page, &time_input); /* The page itself; its children per step. */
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
    sleep_row = chronvs_arc_list_add(&arc, LV_SYMBOL_EYE_CLOSE, "Sono", "", false, row_clicked, ROW_SLEEP);
    link_row = chronvs_arc_list_add(&arc, LV_SYMBOL_BLUETOOTH, "Conexão", "", false, row_clicked, ROW_LINK);
    phone_row = chronvs_arc_list_add(&arc, LV_SYMBOL_REFRESH, "Hora pelo celular", "", false, row_clicked,
                                     ROW_PHONE);
    chronvs_arc_list_add(&arc, LV_SYMBOL_BELL, "Localizar celular", "Tocar no celular", false, row_clicked,
                         ROW_FIND);
    chronvs_arc_list_add(&arc, LV_SYMBOL_DOWNLOAD, "Firmware", about.version, false, row_clicked, ROW_FIRMWARE);
    chronvs_arc_list_add(&arc, LV_SYMBOL_POWER, "Desligar", "Até tocar na tela", false, row_clicked, ROW_POWER);
    chronvs_arc_list_finish(&arc);
    chronvs_ui_app_input_bind(list, &menu_input);
    refresh_timer = lv_timer_create(refresh, 250, NULL);
    lv_timer_pause(refresh_timer);
    time_page = create_time(root);
    about_page = create_about(root);
    link_page = create_link(root);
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
