/* Navegação: the phone's turn-by-turn (Google Maps, OsmAnd, CoMaps through
 * Gadgetbridge) as a large arrow, the distance to the turn, the instruction
 * and the arrival time. The link stays open while the app is visible, so
 * each new step arrives at once; the fork resends the current step when the
 * watch connects. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "apps/app_catalog.h"
#include "c3/phone_features.h"
#include "c3/phone_time.h"
#include "ui/Notas_font.h"
#include "ui/Relogio_widgets.h"
#include "ui/app_input.h"
#include "ui/control_style.h"
#include "ui/system_ui.h"

static lv_obj_t *arrow, *distance, *instruction, *arrival;
static lv_timer_t *refresh;
static uint32_t shown_serial = UINT32_MAX;
static bool shown_active = true;
static uint8_t action;

static void back(void) { chronvs_app_open("apps"); }
static chronvs_ui_app_input_t input = {.back = back};

static void set_label(lv_obj_t *label, const char *text) {
    if (strcmp(lv_label_get_text(label), text)) lv_label_set_text(label, text);
}

/* Direction of the exit in degrees, 0 ahead, positive to the right. */
static int turn_angle(uint8_t step) {
    static const int16_t angles[] = {
        [1] = 0, [2] = -90, [3] = -45, [4] = -135, [5] = 90, [6] = 45, [7] = 135, [8] = -25, [9] = 25,
        [13] = 90, [14] = -90, [15] = 0, [16] = 180,
    };
    return step < sizeof(angles) / sizeof(angles[0]) ? angles[step] : 0;
}

static void line(lv_draw_ctx_t *ctx, const lv_draw_line_dsc_t *dsc, int x0, int y0, int x1, int y1) {
    const lv_point_t a = {(lv_coord_t)x0, (lv_coord_t)y0}, b = {(lv_coord_t)x1, (lv_coord_t)y1};
    lv_draw_line(ctx, dsc, &a, &b);
}

/* Head of an arrow ending at (x, y) and pointing at angle (0 up). */
static void head(lv_draw_ctx_t *ctx, const lv_draw_line_dsc_t *dsc, int x, int y, float angle, int size) {
    for (int side = -1; side <= 1; side += 2) {
        const float back = angle + (float)M_PI + side * 0.6f;
        line(ctx, dsc, x, y, x + (int)(sinf(back) * size), y - (int)(cosf(back) * size));
    }
}

static void draw_arrow(lv_event_t *event) {
    lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(event);
    lv_area_t area;
    lv_obj_get_coords(lv_event_get_target(event), &area);
    const int cx = (area.x1 + area.x2) / 2, cy = (area.y1 + area.y2) / 2;
    const int r = lv_area_get_width(&area) * 2 / 5, size = r / 2;
    lv_draw_line_dsc_t dsc;
    lv_draw_line_dsc_init(&dsc);
    dsc.color = lv_color_hex(CHRONVS_UI_ACCENT);
    dsc.width = CHRONVS_PX(12);
    dsc.round_start = dsc.round_end = 1;
    if (action == 10 || action == 11) { /* U-turn: up, across, back down. */
        const int side = action == 10 ? -1 : 1, x0 = cx - side * r / 2, x1 = cx + side * r / 2;
        line(ctx, &dsc, x0, cy + r, x0, cy - r / 2);
        line(ctx, &dsc, x0, cy - r / 2, x1, cy - r / 2);
        line(ctx, &dsc, x1, cy - r / 2, x1, cy + r / 2);
        head(ctx, &dsc, x1, cy + r / 2, (float)M_PI, size);
        return;
    }
    const float angle = (float)turn_angle(action) * (float)M_PI / 180.0f;
    const bool roundabout = action >= 13 && action <= 16;
    if (roundabout) {
        lv_draw_arc_dsc_t ring;
        lv_draw_arc_dsc_init(&ring);
        ring.color = dsc.color;
        ring.width = CHRONVS_PX(8);
        const lv_point_t center = {(lv_coord_t)cx, (lv_coord_t)cy};
        lv_draw_arc(ctx, &ring, &center, (uint16_t)(r / 2), 0, 360);
    }
    const int start = roundabout ? r / 2 : 0;
    line(ctx, &dsc, cx, cy + r, cx, cy + start);
    const int x0 = cx + (int)(sinf(angle) * start), y0 = cy - (int)(cosf(angle) * start);
    const int x1 = cx + (int)(sinf(angle) * r), y1 = cy - (int)(cosf(angle) * r);
    if (!roundabout) line(ctx, &dsc, cx, cy, x1, y1);
    else line(ctx, &dsc, x0, y0, x1, y1);
    head(ctx, &dsc, x1, y1, angle, size);
}

static void poll(lv_timer_t *timer) {
    (void)timer;
    if (chronvs_system_ui_display_is_off()) return;
    chronvs_phone_nav_t nav;
    uint32_t serial;
    const bool active = chronvs_phone_nav_get(&nav, &serial);
    if (active == shown_active && serial == shown_serial) {
        if (!active) set_label(arrival, chronvs_c3_phone_connected() ? "Conectado" : "Conectando...");
        return;
    }
    shown_active = active;
    shown_serial = serial;
    if (!active) {
        lv_obj_add_flag(arrow, LV_OBJ_FLAG_HIDDEN);
        set_label(distance, "");
        set_label(instruction, "Inicie a navegação no celular");
        set_label(arrival, "");
        return;
    }
    action = nav.action;
    const bool special = action == CHRONVS_NAV_FINISH || action == 12 || action == 0;
    if (special) lv_obj_add_flag(arrow, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_clear_flag(arrow, LV_OBJ_FLAG_HIDDEN);
    lv_obj_invalidate(arrow);
    set_label(distance, action == CHRONVS_NAV_FINISH ? LV_SYMBOL_OK : action == 12 ? "?" : nav.distance);
    set_label(instruction, nav.instruction[0] ? nav.instruction :
                           action == CHRONVS_NAV_FINISH ? "Você chegou" : action == 12 ? "Fora da rota" : "");
    char text[24] = "";
    if (nav.eta[0]) snprintf(text, sizeof(text), "Chegada %s", nav.eta);
    set_label(arrival, text);
}

static lv_obj_t *create(lv_obj_t *parent) {
    lv_obj_t *root = lv_obj_create(parent);
    chronvs_Relogio_surface(root);
    lv_obj_add_flag(root, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_PRESS_LOCK);
    arrow = lv_obj_create(root);
    lv_obj_remove_style_all(arrow);
    lv_obj_set_size(arrow, CHRONVS_PX(130), CHRONVS_PX(130));
    lv_obj_align(arrow, LV_ALIGN_TOP_MID, 0, CHRONVS_PX(48));
    lv_obj_clear_flag(arrow, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(arrow, draw_arrow, LV_EVENT_DRAW_MAIN, NULL);
    distance = chronvs_Relogio_label(root, "", 222, CHRONVS_FONT_48);
    instruction = chronvs_Relogio_text(root, "", 286, 300, &chronvs_Notas_font, LV_LABEL_LONG_WRAP);
    arrival = chronvs_Relogio_text(root, "", 344, 240, &chronvs_Notas_font, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_color(arrival, lv_color_hex(CHRONVS_UI_TEXT_DIM), 0);
    chronvs_ui_app_input_bind(root, &input);
    return root;
}

static void show(void) {
    shown_serial = UINT32_MAX;
    if (!refresh) refresh = lv_timer_create(poll, 250, NULL);
    lv_timer_resume(refresh);
    poll(NULL);
}

static void hide(void) { lv_timer_pause(refresh); }

/* A bent arrow: up, then to the right, in the 44 px (reference) icon box. */
static void icon(lv_obj_t *parent) {
    static const int16_t reference[2][3][2] = {{{12, 36}, {12, 16}, {34, 16}}, {{26, 8}, {34, 16}, {26, 24}}};
    static lv_point_t points[2][3];
    for (unsigned i = 0; i < 2; ++i) {
        for (unsigned p = 0; p < 3; ++p)
            points[i][p] = (lv_point_t){CHRONVS_PX(reference[i][p][0]), CHRONVS_PX(reference[i][p][1])};
        lv_obj_t *path = lv_line_create(parent);
        lv_line_set_points(path, points[i], 3);
        lv_obj_set_style_line_width(path, CHRONVS_PX(7), 0);
        lv_obj_set_style_line_color(path, lv_color_hex(CHRONVS_UI_ACCENT), 0);
        lv_obj_set_style_line_rounded(path, true, 0);
        lv_obj_set_pos(path, 0, 0);
    }
}

static const chronvs_app_t navigation_app = {
    .id = "navigation", .name = "Navegação", .launcher_visible = true,
    .create = create, .create_icon = icon, .on_show = show, .on_hide = hide,
};
CHRONVS_REGISTER_APP(navigation_app)
