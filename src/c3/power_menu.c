#include "c3/power_menu.h"

#include "c3/board.h"
#include "c3/phone_time.h"
#include "core/app_manager.h"
#include "services/Relogio_service.h"
#include "services/wifi_session_service.h"
#include "ui/Notas_font.h"
#include "ui/Relogio_widgets.h"
#include "ui/app_input.h"

enum { IDLE, OPEN, CANCEL, CONFIRM };
static int pending;
static bool shutting_down;
static lv_obj_t *overlay;

static void cancel(void) { pending = CANCEL; }
static chronvs_ui_app_input_t input = {.back = cancel};

static void choose(lv_event_t *event) {
    pending = (intptr_t)lv_event_get_user_data(event);
}

void chronvs_c3_power_menu_request(void) {
    if (!overlay) pending = OPEN;
}

static void show_confirmation(void) {
    overlay = lv_obj_create(lv_layer_top());
    chronvs_Relogio_surface(overlay);
    lv_obj_clear_flag(overlay, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_flag(overlay, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_t *title = chronvs_Relogio_label(overlay, "Desligar o relógio?", 115,
                                           &chronvs_Notas_font);
    lv_obj_set_style_text_color(title, lv_color_hex(CHRONVS_UI_ACCENT), 0);
    lv_obj_t *button = chronvs_Relogio_action(overlay, "Desligar", 0, 161,
        CHRONVS_UI_ACTION_WIDTH, false, choose, CONFIRM);
    lv_obj_add_flag(button, LV_OBJ_FLAG_PRESS_LOCK);
    button = chronvs_Relogio_action(overlay, "Cancelar", 0, 231,
        CHRONVS_UI_ACTION_WIDTH, true, choose, CANCEL);
    lv_obj_add_flag(button, LV_OBJ_FLAG_PRESS_LOCK);
    chronvs_Relogio_label(overlay, "Toque na tela para acordar", 301, CHRONVS_FONT_16);
    chronvs_ui_app_input_bind(overlay, &input);
}

bool chronvs_c3_power_menu_poll(void) {
    if (shutting_down) {
        if (!chronvs_wifi_session_active() && !chronvs_c3_phone_time_active())
            chronvs_c3_board_power_off();
        return true;
    }

    int action = pending;
    pending = IDLE;
    if (chronvs_Relogio_alert() != -2) action = CANCEL;
    if (overlay && (action == CANCEL || action == CONFIRM)) {
        lv_obj_del(overlay);
        overlay = NULL;
    }
    if (action == OPEN) show_confirmation();
    if (action == CONFIRM) {
        /* Let the current app finish persisting edits through on_hide. */
        chronvs_app_open("watch");
        chronvs_c3_phone_sync_stop();
        if (!chronvs_wifi_session_active() && !chronvs_c3_phone_time_active())
            chronvs_c3_board_power_off();
        overlay = lv_obj_create(lv_layer_top());
        chronvs_Relogio_surface(overlay);
        lv_obj_clear_flag(overlay, LV_OBJ_FLAG_EVENT_BUBBLE);
        lv_obj_add_flag(overlay, LV_OBJ_FLAG_CLICKABLE);
        chronvs_Relogio_label(overlay, "Desligando...", 194, &chronvs_Notas_font);
        shutting_down = true;
    }
    return shutting_down;
}
