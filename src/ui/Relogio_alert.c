#include "ui/Relogio_alert.h"
#include "ui/Relogio_widgets.h"
#include "ui/system_ui.h"
#include "services/Relogio_service.h"
#include "services/sound_service.h"
#include "ui/Notas_font.h"
#ifdef CHRONVS_COMPACT_C3
#include "services/phone_calendar.h"
/* Alert code for a phone calendar event, outside the clock service range. */
enum { PHONE_EVENT_ALERT = -10 };
static int32_t shown_event = -1;
#endif

static lv_obj_t *overlay;
static int shown = -2;
static lv_obj_t *error_text;

static void dismiss(lv_event_t *event) {
#ifdef CHRONVS_COMPACT_C3
    if (shown == PHONE_EVENT_ALERT) {
        chronvs_phone_calendar_dismiss(shown_event);
        shown = -3;
        return;
    }
#endif
    if (shown >= CHRONVS_ALARM_LIMIT &&
        !chronvs_reminder_complete(shown - CHRONVS_ALARM_LIMIT)) {
        lv_label_set_text(error_text, "Falha ao salvar. Tente novamente.");
        return;
    }
    if (shown < CHRONVS_ALARM_LIMIT)
        chronvs_Relogio_dismiss((uintptr_t)lv_event_get_user_data(event));
#ifndef CHRONVS_COMPACT_C3
    chronvs_sound_set_ringing(false);
#endif
    /* Defer tree changes until after input dispatch. */
    shown = -3;
}
void chronvs_Relogio_alert_poll(void) {
    int alert = chronvs_Relogio_alert();
#ifdef CHRONVS_COMPACT_C3
    chronvs_phone_event_t phone_event;
    const bool phone_alert = alert == -2 && chronvs_phone_calendar_alert(&phone_event);
    if (phone_alert) alert = PHONE_EVENT_ALERT;
    if (alert != -2) chronvs_system_ui_notify_activity();
    if (shown == alert && (!phone_alert || shown_event == phone_event.id)) return;
    shown_event = phone_alert ? phone_event.id : -1;
#else
    if (alert != -2) chronvs_system_ui_notify_activity();
    if (shown == alert) return;
#endif
    if (overlay) { lv_obj_del(overlay); overlay = NULL; }
    shown = alert;
#ifndef CHRONVS_COMPACT_C3
    chronvs_sound_set_ringing(false);
#endif
    if (alert == -2) return;
    lv_indev_t *input = lv_indev_get_next(NULL);
    while (input) { lv_indev_wait_release(input); input = lv_indev_get_next(input); }
    overlay = lv_obj_create(lv_layer_top());
    chronvs_Relogio_surface(overlay);
    lv_obj_clear_flag(overlay, LV_OBJ_FLAG_EVENT_BUBBLE);
#ifdef CHRONVS_COMPACT_C3
    if (phone_alert) {
        lv_obj_t *kind = chronvs_Relogio_label(overlay, "Evento do celular", 40, CHRONVS_FONT_18);
        lv_obj_set_style_text_color(kind, lv_color_hex(CHRONVS_UI_ACCENT), 0);
        lv_obj_t *text = chronvs_Relogio_label(overlay, phone_event.title, 96, &chronvs_Notas_font);
        lv_obj_set_size(text, CHRONVS_PX(280), CHRONVS_PX(84));
        lv_label_set_long_mode(text, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_align(text, LV_TEXT_ALIGN_CENTER, 0);
        chronvs_time_t start, end;
        lv_obj_t *time = chronvs_Relogio_label(overlay, "", 194, CHRONVS_FONT_24);
        if (chronvs_phone_calendar_local(phone_event.start, false, &start) &&
            chronvs_phone_calendar_local(phone_event.start + phone_event.duration, false, &end))
            lv_label_set_text_fmt(time, phone_event.duration ? "%02u:%02u - %02u:%02u" : "%02u:%02u",
                start.hour, start.minute, end.hour, end.minute);
        lv_obj_t *place = chronvs_Relogio_label(overlay, phone_event.location, 236, &chronvs_Notas_font);
        lv_obj_set_size(place, CHRONVS_PX(260), lv_font_get_line_height(&chronvs_Notas_font));
        lv_label_set_long_mode(place, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_align(place, LV_TEXT_ALIGN_CENTER, 0);
        chronvs_Relogio_action(overlay, "OK", 0, 290, CHRONVS_UI_ACTION_WIDTH, false, dismiss, 0);
        return;
    }
#endif
    lv_obj_t *title = chronvs_Relogio_label(overlay, alert == -1 ? "Timer acabou" :
        alert >= CHRONVS_ALARM_LIMIT ? "Lembrete" : "Alarme", 34, CHRONVS_FONT_24);
    lv_obj_set_style_text_color(title, lv_color_hex(CHRONVS_UI_ACCENT), 0);
    if (alert == -1) {
        const int minutes[] = {1,5,10,15,30,60,120};
        const char *texts[] = {"+1", "+5", "+10", "+15", "+30", "+60", "+120"};
        for (int i = 0; i < 7; ++i)
            chronvs_Relogio_circle(overlay, texts[i], i, 88, dismiss, minutes[i]);
        chronvs_Relogio_action(overlay, "Parar", 0, 314, CHRONVS_UI_ACTION_WIDTH, false, dismiss, 0);
    } else if (alert >= CHRONVS_ALARM_LIMIT) {
        const chronvs_reminder_t *r = chronvs_reminder_get(alert - CHRONVS_ALARM_LIMIT);
        lv_obj_t *text = chronvs_Relogio_label(overlay, r ? r->title : "", 112, &chronvs_Notas_font);
        lv_obj_set_width(text, CHRONVS_PX(280));
        lv_obj_set_style_text_align(text, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_t *time = chronvs_Relogio_label(overlay, "", 220, CHRONVS_FONT_18);
        if (r) lv_label_set_text_fmt(time, "%02u/%02u/%04u  %02u:%02u",
            r->day, r->month, 2000u+r->year, r->hour, r->minute);
        chronvs_Relogio_action(overlay, "Concluir", 0, 280, CHRONVS_UI_ACTION_WIDTH, false, dismiss, 0);
        error_text = chronvs_Relogio_label(overlay, "", 346, CHRONVS_FONT_12);
    } else {
        const chronvs_alarm_t *alarm = chronvs_alarm_get(alert);
        lv_obj_t *time = chronvs_Relogio_label(overlay, "", 126, CHRONVS_FONT_48);
        if (alarm) lv_label_set_text_fmt(time, "%02u:%02u", alarm->hour, alarm->minute);
        chronvs_Relogio_action(overlay, "+5 min", -66, 264, CHRONVS_UI_PAIR_WIDTH, true, dismiss, 5);
        chronvs_Relogio_action(overlay, "Parar", 66, 264, CHRONVS_UI_PAIR_WIDTH, false, dismiss, 0);
    }
#ifndef CHRONVS_COMPACT_C3
    chronvs_sound_set_ringing(true);
#endif
}
