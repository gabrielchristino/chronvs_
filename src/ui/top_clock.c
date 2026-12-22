#include "ui/top_clock.h"

#include <stdio.h>
#include <string.h>

#include "core/app_manager.h"
#include "services/Relogio_service.h"
#include "ui/Notas_font.h"
#include "ui/control_style.h"
#include "ui/layout.h"
#include "ui/system_ui.h"

#define TOP_CLOCK_Y 12 /* Reference pixels; titles start at 44. */

static lv_obj_t *label;

/* Every 500 ms, but the label only changes (and redraws) once a minute or
 * when the app on screen changes. Nothing runs with the display off. */
static void refresh(lv_timer_t *timer) {
    (void)timer;
    if (chronvs_system_ui_display_is_off()) return;
    const char *id = chronvs_app_active_id();
    chronvs_time_t now;
    const bool shown = id && strcmp(id, "watch") && strcmp(id, "apps") && chronvs_Relogio_time(&now);
    if (!shown) {
        if (!lv_obj_has_flag(label, LV_OBJ_FLAG_HIDDEN)) lv_obj_add_flag(label, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    char text[8];
    snprintf(text, sizeof(text), "%02u:%02u", now.hour, now.minute);
    if (strcmp(lv_label_get_text(label), text)) lv_label_set_text(label, text);
    if (lv_obj_has_flag(label, LV_OBJ_FLAG_HIDDEN)) lv_obj_clear_flag(label, LV_OBJ_FLAG_HIDDEN);
}

void chronvs_top_clock_init(void) {
    if (label) return;
    label = lv_label_create(lv_scr_act());
    lv_label_set_text(label, "");
    lv_obj_set_style_text_font(label, &chronvs_Notas_font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(CHRONVS_UI_TEXT_DIM), 0);
    lv_obj_align(label, LV_ALIGN_TOP_MID, 0, CHRONVS_PX(TOP_CLOCK_Y));
    lv_obj_clear_flag(label, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(label, LV_OBJ_FLAG_HIDDEN);
    lv_timer_create(refresh, 500, NULL);
}
