/* Firmware update progress screen (docs/ota.md, docs/interface.md). */
#include "c3/ota_ui.h"

#include <stdio.h>

#include "c3/phone_ota.h"
#include "ui/Notas_font.h"
#include "ui/Relogio_widgets.h"
#include "ui/layout.h"
#include "ui/system_ui.h"

static lv_obj_t *overlay, *ring, *title, *percent, *note;
static chronvs_phone_ota_stage_t shown_stage = CHRONVS_OTA_STAGE_IDLE;
static int shown_percent = -1;

static lv_obj_t *line(const char *text, int y, const lv_font_t *font, uint32_t color) {
    lv_obj_t *label = chronvs_Relogio_text(overlay, text, y, 300, font, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    return label;
}

static void build(void) {
    lv_indev_t *input = lv_indev_get_next(NULL);
    while (input) { lv_indev_wait_release(input); input = lv_indev_get_next(input); }
    overlay = lv_obj_create(lv_layer_top());
    chronvs_Relogio_surface(overlay);
    /* Swallows touches: nothing else runs while the image is written. */
    lv_obj_add_flag(overlay, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(overlay, LV_OBJ_FLAG_EVENT_BUBBLE);
    ring = lv_arc_create(overlay);
    lv_obj_set_size(ring, CHRONVS_PX(380), CHRONVS_PX(380));
    lv_obj_center(ring);
    lv_arc_set_rotation(ring, 270);
    lv_arc_set_bg_angles(ring, 0, 360);
    lv_arc_set_range(ring, 0, 100);
    lv_arc_set_value(ring, 0);
    chronvs_ui_style_arc(ring);
    lv_obj_remove_style(ring, NULL, LV_PART_KNOB);
    lv_obj_clear_flag(ring, LV_OBJ_FLAG_CLICKABLE);
    /* The Notas font has the accents; Montserrat 28 only ASCII (the percent). */
    title = line("", 112, &chronvs_Notas_font, CHRONVS_UI_ACCENT);
    percent = line("", 162, CHRONVS_FONT_48, CHRONVS_UI_TEXT);
    note = line("", 240, &chronvs_Notas_font, CHRONVS_UI_TEXT_DIM);
}

static void show(chronvs_phone_ota_stage_t stage, int value) {
    if (stage == shown_stage && value == shown_percent) return;
    if (stage != shown_stage) {
        if (stage == CHRONVS_OTA_STAGE_RECEIVING) {
            lv_label_set_text(title, "Atualizando");
            lv_label_set_text(note, "Mantenha o celular\npor perto");
        } else if (stage == CHRONVS_OTA_STAGE_RESTARTING) {
            lv_label_set_text(title, "Atualizado");
            lv_label_set_text(note, "Reiniciando...");
        } else {
            lv_label_set_text(title, "Falha na atualização");
            lv_label_set_text(note, "O firmware atual\ncontinua");
        }
    }
    shown_stage = stage;
    shown_percent = value;
    lv_arc_set_value(ring, value);
    if (stage == CHRONVS_OTA_STAGE_FAILED) {
        lv_label_set_text(percent, "");
        lv_obj_set_style_arc_color(ring, lv_color_hex(CHRONVS_UI_OUTLINE), LV_PART_INDICATOR);
    } else {
        lv_label_set_text_fmt(percent, "%d%%", value);
    }
}

void chronvs_c3_ota_ui_poll(void) {
    chronvs_phone_ota_progress_t progress;
    chronvs_phone_ota_progress(&progress);
    if (progress.stage == CHRONVS_OTA_STAGE_IDLE) {
        if (overlay) {
            lv_obj_del(overlay);
            overlay = ring = title = percent = note = NULL;
            shown_stage = CHRONVS_OTA_STAGE_IDLE;
            shown_percent = -1;
        }
        return;
    }
    /* Keeps the display on, like a ringing call: the watch restarts at the end. */
    chronvs_system_ui_notify_activity();
    if (!overlay) build();
    int value = progress.total ? (int)((uint64_t)progress.done * 100 / progress.total) : 0;
    if (progress.stage == CHRONVS_OTA_STAGE_RESTARTING) value = 100;
    /* A failure keeps the ring where the transfer stopped. */
    if (progress.stage == CHRONVS_OTA_STAGE_FAILED && shown_percent >= 0) value = shown_percent;
    show(progress.stage, value);
}
