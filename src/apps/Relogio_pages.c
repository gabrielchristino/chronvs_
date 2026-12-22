#include "apps/Relogio_pages.h"
#include <stdio.h>
#include <string.h>
#include "c3/phone_features.h"
#include "services/Relogio_service.h"
#include "ui/Relogio_widgets.h"
#include "ui/system_ui.h"
#include "ui/Notas_font.h"
#include "ui/arc_list.h"

typedef enum { LIST, HOUR, MINUTE, DAYS, DETAIL } alarm_view_t;
static lv_obj_t *surface, *timer_text, *value_text, *arc, *error_text, *create_button;
static lv_obj_t *alarm_list;
static chronvs_arc_list_t alarm_rows;
static uint32_t shown_phone_alarm_revision;
static unsigned page, selected;
static alarm_view_t view;
static uint8_t hour, minute, days;
static bool dirty;
static uint32_t previous_remaining = UINT32_MAX;
static bool previous_running;
static const char *day_names[] = {"dom", "seg", "ter", "qua", "qui", "sex", "sab"};

static void rebuild(void);
static void activity(void) { chronvs_system_ui_notify_activity(); }
static void timer_action(lv_event_t *e) {
    activity();
    unsigned value = (uintptr_t)lv_event_get_user_data(e);
    if (value) chronvs_timer_start(value); else chronvs_timer_cancel();
    dirty = true;
}
static void open_alarm(lv_event_t *e) {
    activity();
    int index = (intptr_t)lv_event_get_user_data(e);
    if (index < 0) { hour = minute = days = 0; view = HOUR; }
    else { selected = index; view = DETAIL; }
    dirty = true;
}
static void next_step(lv_event_t *e) {
    (void)e;
    activity();
    if (view == HOUR) { hour = lv_arc_get_value(arc); view = MINUTE; }
    else if (view == MINUTE) { minute = lv_arc_get_value(arc); view = DAYS; }
    else if (view == DAYS) {
        if (!chronvs_alarm_create(hour, minute, days)) {
            lv_label_set_text(error_text, "Falha ao salvar");
            return;
        }
        view = LIST;
    }
    dirty = true;
}
static void delete_alarm(lv_event_t *e) {
    (void)e;
    activity();
    if (!chronvs_alarm_delete(selected)) {
        lv_label_set_text(error_text, "Falha ao excluir");
        return;
    }
    view = LIST;
    dirty = true;
}
static void choose_day(lv_event_t *e) {
    activity();
    unsigned bit = 1u << (uintptr_t)lv_event_get_user_data(e);
    days ^= bit;
    lv_obj_t *button = lv_event_get_target(e);
    if (days & bit) lv_obj_add_state(button, LV_STATE_CHECKED);
    else lv_obj_clear_state(button, LV_STATE_CHECKED);
    if (days) lv_obj_clear_state(create_button, LV_STATE_DISABLED);
    else lv_obj_add_state(create_button, LV_STATE_DISABLED);
}
static void noop(lv_event_t *e) { (void)e; }
static void arc_changed(lv_event_t *e) {
    (void)e;
    activity();
    /* Text is coalesced by the app's 20 ms UI timer. */
}
static void title(const char *text) {
    lv_obj_t *label = chronvs_Relogio_label(surface, text, 44, &chronvs_Notas_font); /* Below the top clock. */
    lv_obj_set_style_text_color(label, lv_color_hex(0xF2B84B), 0);
}
/* Days since 2000-01-01 (a Saturday) for a full year, month 1-12, day. */
static int32_t days_since_2000(int year, int month, int day) {
    year -= month <= 2;
    const int era = year / 400, of_era = year - era * 400;
    const int of_year = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    return era * 146097 + of_era * 365 + of_era / 4 - of_era / 100 + of_year - 719468 - 10957;
}

static int32_t shown_phone_next = -1;

/* The phone's next clock alarm (AlarmManager), under the title: "Celular
 * 07:30" today, with the weekday otherwise. Only shown, not rung here. */
static void phone_next_alarm(void) {
    chronvs_phone_status_t status;
    shown_phone_next = chronvs_phone_status_get(&status) ? status.alarm_minute : 0;
    chronvs_time_t now;
    if (shown_phone_next <= 0 || !chronvs_Relogio_time(&now)) return;
    const int32_t day = shown_phone_next / 1440, minute = shown_phone_next % 1440;
    const int32_t today = days_since_2000(2000 + now.year, now.month, now.day);
    if (day < today || day > today + 6) return;
    char text[32];
    snprintf(text, sizeof(text), "Celular %02ld:%02ld%s%s", (long)(minute / 60), (long)(minute % 60),
             day == today ? "" : " ", day == today ? "" : day_names[(day + 6) % 7]);
    lv_obj_t *label = chronvs_Relogio_label(surface, text, 74, CHRONVS_FONT_12);
    lv_obj_set_style_text_color(label, lv_color_hex(CHRONVS_UI_TEXT_DIM), 0);
}

static void make_days(bool editable) {
    for (unsigned i = 0; i < 7; ++i) {
        lv_obj_t *button = chronvs_Relogio_circle(surface, day_names[i], i, 94,
                                              editable ? choose_day : noop, i);
        if (days & (1 << i)) lv_obj_add_state(button, LV_STATE_CHECKED);
        if (!editable) lv_obj_clear_flag(button, LV_OBJ_FLAG_CLICKABLE);
    }
}
static void rebuild(void) {
    dirty = false;
    lv_obj_clean(surface);
    timer_text = value_text = arc = error_text = create_button = NULL;
    alarm_list = NULL;
    if (page == 1) {
        title("Timer");
        if (chronvs_timer_running()) {
            timer_text = chronvs_Relogio_label(surface, "", 150, CHRONVS_FONT_48);
            chronvs_Relogio_label(surface, "EM CONTAGEM", 112, CHRONVS_FONT_12);
            chronvs_Relogio_action(surface, "Cancelar", 0, 264, CHRONVS_UI_ACTION_WIDTH, true, timer_action, 0);
        } else {
            const unsigned values[] = {1,5,10,15,30,60,120};
            const char *texts[] = {"1", "5", "10", "15", "30", "60", "120"};
            for (unsigned i = 0; i < 7; ++i)
                chronvs_Relogio_circle(surface, texts[i], i, 108, timer_action, values[i]);
        }
        previous_remaining = UINT32_MAX;
        previous_running = chronvs_timer_running();
        return;
    }
    if (view == LIST) {
        title("Alarmes");
        phone_next_alarm();
        unsigned local_count = 0;
        for (unsigned i = 0; i < CHRONVS_ALARM_LIMIT; ++i) {
            if (!chronvs_alarm_get(i)) continue;
            if (i < CHRONVS_LOCAL_ALARM_LIMIT) ++local_count;
        }
        /* Launcher-style list under the title; "Novo alarme" is the last row. */
        alarm_list = chronvs_arc_list_create(&alarm_rows, surface);
        lv_obj_add_flag(alarm_list, LV_OBJ_FLAG_EVENT_BUBBLE);
        chronvs_arc_list_set_top(&alarm_rows, 98);
        for (unsigned i = 0; i < CHRONVS_ALARM_LIMIT; ++i) {
            const chronvs_alarm_t *alarm = chronvs_alarm_get(i);
            if (!alarm) continue;
            char time[8], detail[48] = "";
            snprintf(time, sizeof(time), "%02u:%02u", alarm->hour, alarm->minute);
            const bool phone = i >= CHRONVS_LOCAL_ALARM_LIMIT;
            if (phone && chronvs_alarm_phone_once(i)) strcpy(detail, "Uma vez");
            else if (alarm->days == 0x7F) strcpy(detail, "Todo dia");
            else if (alarm->days == 0x3E) strcpy(detail, "Dias úteis");
            else for (unsigned d = 0; d < 7; ++d) {
                if (!(alarm->days & (1u << d))) continue;
                if (detail[0]) strcat(detail, " ");
                strcat(detail, day_names[d]);
            }
            if (phone) strcat(detail, detail[0] ? " · Celular" : "Celular");
            chronvs_arc_list_add(&alarm_rows, LV_SYMBOL_BELL, time, detail, false, open_alarm, i);
        }
        char detail[32];
        const bool full = local_count == CHRONVS_LOCAL_ALARM_LIMIT;
        if (full) snprintf(detail, sizeof(detail), "Limite de %u", CHRONVS_LOCAL_ALARM_LIMIT);
        else snprintf(detail, sizeof(detail), "%u de %u", local_count, CHRONVS_LOCAL_ALARM_LIMIT);
        lv_obj_t *new_row = chronvs_arc_list_add(&alarm_rows, LV_SYMBOL_PLUS, "Novo alarme", detail, !full,
                                                 open_alarm, -1);
        if (full) lv_obj_add_state(new_row, LV_STATE_DISABLED);
        chronvs_arc_list_finish(&alarm_rows);
    } else if (view == HOUR || view == MINUTE) {
        title(view == HOUR ? "Escolha a hora" : "Escolha o minuto");
        arc = lv_arc_create(surface);
        lv_obj_set_size(arc, CHRONVS_PX(260), CHRONVS_PX(260));
        lv_obj_align(arc, LV_ALIGN_TOP_MID, 0, CHRONVS_PX(82));
        lv_arc_set_rotation(arc, 135);
        lv_arc_set_bg_angles(arc, 0, 270);
        lv_arc_set_range(arc, 0, view == HOUR ? 23 : 59);
        lv_arc_set_value(arc, view == HOUR ? hour : minute);
        chronvs_ui_style_arc(arc);
        lv_obj_add_event_cb(arc, arc_changed, LV_EVENT_VALUE_CHANGED, NULL);
        value_text = chronvs_Relogio_label(surface, "", 176, CHRONVS_FONT_48);
        chronvs_Relogio_label(surface, view == HOUR ? "00 - 23" : "00 - 59", 238, CHRONVS_FONT_12);
        chronvs_Relogio_label(surface, "Deslize para cima", 370, CHRONVS_FONT_12);
    } else {
        if (view == DETAIL) {
            const chronvs_alarm_t *alarm = chronvs_alarm_get(selected);
            if (!alarm) { view = LIST; dirty = true; return; }
            hour = alarm->hour; minute = alarm->minute; days = alarm->days;
        }
        char text[24];
        snprintf(text, sizeof(text), "%02u:%02u", hour, minute);
        title(text);
        if (view == DETAIL && selected >= CHRONVS_LOCAL_ALARM_LIMIT) {
            if (chronvs_alarm_phone_once(selected))
                chronvs_Relogio_label(surface, "Uma vez", 170, CHRONVS_FONT_24);
            else make_days(false);
            chronvs_Relogio_label(surface, "Edite no Gadgetbridge", 326, CHRONVS_FONT_18);
            return;
        }
        make_days(view == DAYS);
        create_button = chronvs_Relogio_action(surface, view == DAYS ? "Criar" : "Excluir", 0,
                                            314, CHRONVS_UI_ACTION_WIDTH, view == DETAIL,
                                            view == DAYS ? next_step : delete_alarm, 0);
        if (view == DAYS && !days) lv_obj_add_state(create_button, LV_STATE_DISABLED);
    }
}

void chronvs_Relogio_pages_init(lv_obj_t *parent) {
    /* A new Relogio screen: forget the objects of a released one. */
    timer_text = value_text = arc = error_text = create_button = alarm_list = NULL;
    page = 0;
    dirty = false;
    surface = lv_obj_create(parent);
    chronvs_Relogio_surface(surface);
    lv_obj_add_flag(surface, LV_OBJ_FLAG_HIDDEN);
}
void chronvs_Relogio_pages_show(unsigned next) {
    page = next;
    if (!page) { lv_obj_add_flag(surface, LV_OBJ_FLAG_HIDDEN); return; }
    view = LIST;
    lv_obj_clear_flag(surface, LV_OBJ_FLAG_HIDDEN);
    dirty = true;
}
bool chronvs_Relogio_pages_back(void) {
    if (page != 2 || view == LIST) return false;
    if (view == MINUTE) { minute = lv_arc_get_value(arc); view = HOUR; }
    else if (view == DAYS) view = MINUTE;
    else view = LIST;
    dirty = true;
    return true;
}
bool chronvs_Relogio_pages_editing(void) { return page == 2 && view != LIST; }
bool chronvs_Relogio_pages_can_swipe_vertical(lv_obj_t *target) {
    if (page != 2 || (view != HOUR && view != MINUTE && view != DAYS)) return false;
    /* The hour/minute arc owns its drag. Vertical navigation starts on the
     * surrounding surface so changing a value cannot also change the step. */
    for (lv_obj_t *obj = target; obj; obj = lv_obj_get_parent(obj)) {
        if (obj == arc) return false;
    }
    return true;
}
bool chronvs_Relogio_pages_vertical(int direction) {
    if (page != 2) return false;
    if (direction > 0) {
        if (view == HOUR) { hour = lv_arc_get_value(arc); view = MINUTE; }
        else if (view == MINUTE) { minute = lv_arc_get_value(arc); view = DAYS; }
        else return false;
    } else {
        if (view == HOUR) view = LIST;
        else if (view == MINUTE) { minute = lv_arc_get_value(arc); view = HOUR; }
        else if (view == DAYS) view = MINUTE;
        else return false;
    }
    activity();
    dirty = true;
    return true;
}
bool chronvs_Relogio_pages_can_swipe_back(lv_obj_t *target) {
    /* Capture this at press time: scrolling back to the top must not also
     * leave the page in the same contact. Outside the list, always allow it. */
    if (page != 2 || view != LIST) return true;
    for (lv_obj_t *obj = target; obj; obj = lv_obj_get_parent(obj)) {
        if (obj == alarm_list) return lv_obj_get_scroll_y(alarm_list) <= 0;
    }
    return true;
}
void chronvs_Relogio_pages_refresh(void) {
    if (!page || chronvs_system_ui_display_is_off()) return;
    const uint32_t revision = chronvs_alarm_phone_revision();
    if (page == 2 && (view == LIST || (view == DETAIL && selected >= CHRONVS_LOCAL_ALARM_LIMIT)) &&
        shown_phone_alarm_revision != revision) {
        shown_phone_alarm_revision = revision;
        dirty = true;
    }
    if (page == 1 && previous_running != chronvs_timer_running()) dirty = true;
    chronvs_phone_status_t status;
    if (page == 2 && view == LIST &&
        (chronvs_phone_status_get(&status) ? status.alarm_minute : 0) != shown_phone_next) dirty = true;
    if (dirty) rebuild();
    if (timer_text) {
        unsigned remaining = chronvs_timer_remaining();
        if (remaining != previous_remaining) {
            previous_remaining = remaining;
            lv_label_set_text_fmt(timer_text, "%02u:%02u", remaining / 60, remaining % 60);
        }
    }
    if (arc && value_text) {
        unsigned value = lv_arc_get_value(arc);
        char text[16];
        snprintf(text, sizeof(text), "%02u:%02u", view == HOUR ? value : hour, view == MINUTE ? value : minute);
        if (strcmp(lv_label_get_text(value_text), text)) lv_label_set_text(value_text, text);
    }
}
