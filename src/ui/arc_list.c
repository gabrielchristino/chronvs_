#include "ui/arc_list.h"

#include <math.h>
#include <string.h>
#include "ui/Notas_font.h"
#include "ui/control_style.h"
#include "ui/system_ui.h"

/* Same geometry as the launcher (412 px reference). */
#define CENTER CHRONVS_PX(206)
#define ROW_HEIGHT CHRONVS_PX(82)
#define ROW_SIZE CHRONVS_PX(64)
#define ROW_TOP (CENTER - ROW_SIZE / 2)
#define ARC_RADIUS CHRONVS_PX(166)
#define FADE_START CHRONVS_PX(130)
#define FADE_END CHRONVS_PX(178)

static void update(lv_timer_t *timer) {
    chronvs_arc_list_t *arc = timer->user_data;
    if (!arc->dirty || chronvs_system_ui_display_is_off()) return;
    arc->dirty = false;
    const int scroll = lv_obj_get_scroll_y(arc->list);
    for (unsigned i = 0; i < arc->count; ++i) {
        int dy = lv_obj_get_y(arc->rows[i]) + ROW_SIZE / 2 - scroll - CENTER;
        const bool above = dy < 0;
        if (dy < 0) dy = -dy;
        const int fade_start = above ? arc->fade_start : FADE_START;
        const int fade_end = above ? arc->fade_end : FADE_END;
        const int clamped = dy > ARC_RADIUS ? ARC_RADIUS : dy;
        const int x = CENTER - ROW_SIZE / 2 - (int)sqrtf((float)(ARC_RADIUS * ARC_RADIUS - clamped * clamped));
        const lv_opa_t opacity = dy >= fade_end ? LV_OPA_TRANSP : dy <= fade_start ? LV_OPA_COVER :
            (fade_end - dy) * LV_OPA_COVER / (fade_end - fade_start);
        if (lv_obj_get_style_translate_x(arc->rows[i], 0) != x)
            lv_obj_set_style_translate_x(arc->rows[i], x, 0);
        if (lv_obj_get_style_opa(arc->rows[i], 0) != opacity)
            lv_obj_set_style_opa(arc->rows[i], opacity, 0);
    }
}

static void scrolled(lv_event_t *event) {
    chronvs_arc_list_t *arc = lv_event_get_user_data(event);
    arc->dirty = true; /* Coalesced by the 20 ms timer. */
}

static void deleted(lv_event_t *event) {
    chronvs_arc_list_t *arc = lv_event_get_user_data(event);
    if (arc->timer) lv_timer_del(arc->timer);
    arc->timer = NULL;
    arc->list = NULL;
    arc->count = 0;
}

lv_obj_t *chronvs_arc_list_create(chronvs_arc_list_t *arc, lv_obj_t *parent) {
    *arc = (chronvs_arc_list_t){.fade_start = FADE_START, .fade_end = FADE_END};
    arc->list = lv_obj_create(parent);
    lv_obj_remove_style_all(arc->list);
    lv_obj_set_size(arc->list, lv_pct(100), lv_pct(100));
    lv_obj_set_scroll_dir(arc->list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(arc->list, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scroll_snap_y(arc->list, LV_SCROLL_SNAP_CENTER);
    lv_obj_clear_flag(arc->list, LV_OBJ_FLAG_SCROLL_ELASTIC | LV_OBJ_FLAG_SCROLL_CHAIN);
    lv_obj_add_flag(arc->list, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_event_cb(arc->list, scrolled, LV_EVENT_SCROLL, arc);
    lv_obj_add_event_cb(arc->list, deleted, LV_EVENT_DELETE, arc);
    arc->timer = lv_timer_create(update, 20, arc);
    return arc->list;
}

lv_obj_t *chronvs_arc_list_add(chronvs_arc_list_t *arc, const char *badge, const char *title,
                               const char *detail, bool highlight, lv_event_cb_t clicked,
                               intptr_t value) {
    if (arc->count >= CHRONVS_ARC_LIST_LIMIT) return NULL;
    lv_obj_t *row = lv_btn_create(arc->list);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLL_ON_FOCUS);
    chronvs_ui_style_control(row, false);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_COVER, LV_STATE_PRESSED);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_size(row, CHRONVS_PX(290), ROW_SIZE);
    lv_obj_set_pos(row, 0, ROW_TOP + (int)arc->count * ROW_HEIGHT);
    lv_obj_add_flag(row, LV_OBJ_FLAG_EVENT_BUBBLE | LV_OBJ_FLAG_SNAPPABLE);
    lv_obj_add_event_cb(row, clicked, LV_EVENT_CLICKED, (void *)value);

    lv_obj_t *circle = lv_obj_create(row);
    lv_obj_remove_style_all(circle);
    lv_obj_set_size(circle, CHRONVS_PX(60), CHRONVS_PX(60));
    lv_obj_align(circle, LV_ALIGN_LEFT_MID, CHRONVS_PX(2), 0);
    lv_obj_set_style_radius(circle, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(circle, lv_color_hex(highlight ? CHRONVS_UI_ACCENT : CHRONVS_UI_SURFACE), 0);
    lv_obj_set_style_bg_opa(circle, LV_OPA_COVER, 0);
    lv_obj_clear_flag(circle, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *glyph = lv_label_create(circle);
    lv_label_set_text(glyph, badge);
    /* LV_SYMBOL glyphs (U+F000.., UTF-8 0xEF ..) at the size of the launcher
     * icons; initials and emoji keep the text font. */
    const bool symbol = badge && (uint8_t)badge[0] == 0xEF;
    lv_obj_set_style_text_font(glyph, symbol ? &lv_font_montserrat_20 : &chronvs_Notas_font, 0);
    lv_obj_set_style_text_color(glyph, lv_color_hex(highlight ? CHRONVS_UI_PANEL : CHRONVS_UI_ACCENT), 0);
    lv_obj_center(glyph);

    const char *texts[] = {title, detail};
    for (int line = 0; line < 2; ++line) {
        lv_obj_t *label = lv_label_create(row);
        lv_label_set_text(label, texts[line] ? texts[line] : "");
        lv_obj_set_style_text_font(label, &chronvs_Notas_font, 0);
        lv_obj_set_style_text_color(label, lv_color_hex(line ? CHRONVS_UI_TEXT_DIM : CHRONVS_UI_TEXT), 0);
        /* LONG_DOT only truncates with a fixed height: keep each text on one line. */
        lv_obj_set_size(label, CHRONVS_PX(208), lv_font_get_line_height(&chronvs_Notas_font));
        lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
        lv_obj_align(label, LV_ALIGN_LEFT_MID, CHRONVS_PX(76), CHRONVS_PX(line ? 15 : -15));
    }
    arc->rows[arc->count++] = row;
    return row;
}

void chronvs_arc_list_set_top(chronvs_arc_list_t *arc, int top) {
    arc->fade_end = CENTER - CHRONVS_PX(top);
    arc->fade_start = arc->fade_end - (FADE_END - FADE_START);
    arc->dirty = true;
}

void chronvs_arc_list_set_detail(lv_obj_t *row, const char *detail) {
    lv_obj_t *label = row ? lv_obj_get_child(row, 2) : NULL; /* badge, title, detail */
    if (label && strcmp(lv_label_get_text(label), detail ? detail : ""))
        lv_label_set_text(label, detail ? detail : "");
}

void chronvs_arc_list_finish(chronvs_arc_list_t *arc) {
    /* Room below lets the last row reach the center. */
    lv_obj_set_style_pad_bottom(arc->list, CHRONVS_SCREEN_SIZE - ROW_TOP - ROW_SIZE, 0);
    lv_obj_update_layout(arc->list);
    lv_obj_scroll_to_y(arc->list, 0, LV_ANIM_OFF);
    arc->dirty = true;
    update(arc->timer);
}
