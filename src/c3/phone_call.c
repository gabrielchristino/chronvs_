/* Incoming/ongoing phone call overlay for the compact C3 profile. */
#include "c3/phone_call.h"

#include <string.h>

#include "c3/phone_features.h"
#include "c3/phone_time.h"
#include "c3/sleep_schedule.h"
#include "esp_timer.h"
#include "ui/Notas_font.h"
#include "ui/Relogio_widgets.h"
#include "ui/system_ui.h"

/* Without the BLE link the call can no longer be answered from the watch. */
static const int64_t LINK_LOST_US = 5000000;
static lv_obj_t *overlay, *status;
static chronvs_phone_call_t shown;
static int64_t disconnected_since_us;
/* Sent-command count to wait for after a tap; 0 when nothing is pending. */
static uint32_t awaited_sent;

static void respond(lv_event_t *event) {
    chronvs_system_ui_notify_activity();
    const uint32_t before = chronvs_c3_phone_commands_sent();
    const bool queued = chronvs_c3_phone_send((intptr_t)lv_event_get_user_data(event));
    awaited_sent = queued ? before + 1 : 0;
    lv_label_set_text(status, queued ? "Enviando..." : "Tente novamente");
}

static lv_obj_t *centered(const char *text, int y, int width, const lv_font_t *font) {
    lv_obj_t *label = chronvs_Relogio_label(overlay, text, y, font);
    lv_obj_set_size(label, CHRONVS_PX(width), lv_font_get_line_height(font));
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    return label;
}

static void build(const chronvs_phone_call_t *call) {
    lv_indev_t *input = lv_indev_get_next(NULL);
    while (input) { lv_indev_wait_release(input); input = lv_indev_get_next(input); }
    overlay = lv_obj_create(lv_layer_top());
    chronvs_Relogio_surface(overlay);
    lv_obj_add_flag(overlay, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(overlay, LV_OBJ_FLAG_EVENT_BUBBLE);
    const char *title = call->state == CHRONVS_CALL_INCOMING ? "Chamada recebida" :
        call->state == CHRONVS_CALL_OUTGOING ? "Ligando" : "Em chamada";
    lv_obj_t *kind = centered(title, 56, 260, CHRONVS_FONT_18);
    lv_obj_set_style_text_color(kind, lv_color_hex(CHRONVS_UI_ACCENT), 0);
    const char *who = call->name[0] ? call->name : call->number[0] ? call->number : "Desconhecido";
    lv_obj_t *name = centered(who, 112, 290, &chronvs_Notas_font);
    lv_obj_set_height(name, CHRONVS_PX(60));
    centered(call->name[0] ? call->number : "", 180, 260, CHRONVS_FONT_18);
    if (call->state == CHRONVS_CALL_INCOMING) {
        chronvs_Relogio_action(overlay, "Recusar", -66, 246, CHRONVS_UI_PAIR_WIDTH, true, respond,
                               CHRONVS_PHONE_CALL_REJECT);
        chronvs_Relogio_action(overlay, "Atender", 66, 246, CHRONVS_UI_PAIR_WIDTH, false, respond,
                               CHRONVS_PHONE_CALL_ACCEPT);
    } else {
        chronvs_Relogio_action(overlay, "Encerrar", 0, 246, CHRONVS_UI_ACTION_WIDTH, false, respond,
                               CHRONVS_PHONE_CALL_END);
    }
    status = centered("", 318, 240, &chronvs_Notas_font);
}

void chronvs_c3_phone_call_poll(void) {
    chronvs_phone_call_t call;
    chronvs_phone_call_status(&call);
    const int64_t now = esp_timer_get_time();
    if (call.state != CHRONVS_CALL_NONE && !chronvs_c3_phone_connected()) {
        if (!disconnected_since_us) disconnected_since_us = now;
        else if (now - disconnected_since_us >= LINK_LOST_US) {
            chronvs_phone_call_clear();
            call.state = CHRONVS_CALL_NONE;
        }
    } else {
        disconnected_since_us = 0;
    }
    /* Keep the display awake while the phone rings, like the clock alerts;
     * at night a dark display stays dark, as for notifications. */
    if (call.state == CHRONVS_CALL_INCOMING &&
        !(chronvs_sleep_night() && chronvs_system_ui_display_is_off()))
        chronvs_system_ui_notify_activity();
    /* The watch only knows the command left; the phone may still ignore it. */
    if (awaited_sent && status && (int32_t)(chronvs_c3_phone_commands_sent() - awaited_sent) >= 0) {
        lv_label_set_text(status, "Enviado ao celular");
        awaited_sent = 0;
    }
    if (!memcmp(&call, &shown, sizeof(call))) return;
    awaited_sent = 0;
    shown = call;
    if (overlay) {
        lv_obj_del(overlay);
        overlay = status = NULL;
    }
    if (call.state != CHRONVS_CALL_NONE) build(&call);
}

bool chronvs_c3_phone_call_active(void) {
    chronvs_phone_call_t call;
    chronvs_phone_call_status(&call);
    return call.state != CHRONVS_CALL_NONE;
}
