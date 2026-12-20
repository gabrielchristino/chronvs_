#include "apps/app_catalog.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "core/app_manager.h"
#include "core/calculator.h"
#include "ui/Relogio_widgets.h"
#include "ui/app_input.h"
#include "ui/control_style.h"
#include "ui/system_ui.h"

typedef enum { KEY_APPEND, KEY_CLEAR, KEY_DELETE, KEY_EVALUATE } key_action_t;

typedef struct {
    const char *label;
    const char *text;
    int x;
    int y;
    key_action_t action;
    bool accent;
} calculator_key_t;

static const calculator_key_t keys[] = {
    {"C",   NULL, -155, 148, KEY_CLEAR, false},
    {"(",   "(",  -155, 206, KEY_APPEND, false},
    {"DEL", NULL,  155, 148, KEY_DELETE, false},
    {")",   ")",   155, 206, KEY_APPEND, false},
    {"7", "7", -93, 148, KEY_APPEND, false},
    {"8", "8", -31, 148, KEY_APPEND, false},
    {"9", "9",  31, 148, KEY_APPEND, false},
    {"/", "/",  93, 148, KEY_APPEND, false},
    {"4", "4", -93, 206, KEY_APPEND, false},
    {"5", "5", -31, 206, KEY_APPEND, false},
    {"6", "6",  31, 206, KEY_APPEND, false},
    {"x", "*",  93, 206, KEY_APPEND, false},
    {"1", "1", -93, 264, KEY_APPEND, false},
    {"2", "2", -31, 264, KEY_APPEND, false},
    {"3", "3",  31, 264, KEY_APPEND, false},
    {"-", "-",  93, 264, KEY_APPEND, false},
    {"0", "0", -93, 322, KEY_APPEND, false},
    {".", ".", -31, 322, KEY_APPEND, false},
    {"=", NULL,  31, 322, KEY_EVALUATE, true},
    {"+", "+",  93, 322, KEY_APPEND, false},
};

enum { KEY_SIZE = 54, KEY_COUNT = sizeof(keys) / sizeof(keys[0]) };

static lv_obj_t *display, *pad;
static int pressed_key = -1;
static char expression[CHRONVS_CALCULATOR_TEXT_SIZE];
static const char *calculation_error;
static bool evaluated;
static void back(void);
static chronvs_ui_app_input_t input = {.back = back};

static void update_display(void) {
    const char *text = calculation_error ? calculation_error : expression;
    char tail[20];
    if (!calculation_error && strlen(text) > 19) {
        strcpy(tail, "...");
        strcat(tail, text + strlen(text) - 16);
        text = tail;
    }
    lv_label_set_text(display, *text ? text : "0");
    lv_obj_set_style_text_font(display,
        calculation_error ? CHRONVS_FONT_18 : CHRONVS_FONT_24, 0);
}

static void press_key(const calculator_key_t *key) {
    calculation_error = NULL;
    size_t length = strlen(expression);

    switch (key->action) {
    case KEY_CLEAR:
        expression[0] = 0;
        evaluated = false;
        break;
    case KEY_DELETE:
        if (length) expression[length - 1] = 0;
        evaluated = false;
        break;
    case KEY_EVALUATE: {
        double result;
        if (chronvs_calculator_evaluate(expression, &result, &calculation_error)) {
            snprintf(expression, sizeof(expression), "%.12g", result == 0 ? 0.0 : result);
            evaluated = true;
        }
        break;
    }
    case KEY_APPEND:
        if (evaluated && (isdigit((unsigned char)key->text[0]) ||
                          key->text[0] == '.' || key->text[0] == '(')) {
            length = 0;
        }
        if (length + strlen(key->text) >= sizeof(expression)) {
            calculation_error = "Limite de 64 caracteres";
            break;
        }
        strcpy(expression + length, key->text);
        evaluated = false;
        break;
    }
    update_display();
}

/* ---- Keypad: one object draws the 20 round keys and maps touches to them.
 * Same geometry and colors as chronvs_Relogio_button() with the shared
 * control styles; 20 buttons with labels cost ~8.8 KB of LVGL heap. ----- */

static void key_area(unsigned index, lv_area_t *area) {
    lv_area_t root;
    lv_obj_get_coords(lv_obj_get_parent(pad), &root);
    const lv_coord_t size = CHRONVS_PX(KEY_SIZE);
    area->x1 = root.x1 + (lv_area_get_width(&root) - size) / 2 + CHRONVS_PX(keys[index].x);
    area->y1 = root.y1 + CHRONVS_PX(keys[index].y);
    area->x2 = area->x1 + size - 1;
    area->y2 = area->y1 + size - 1;
}

static int key_at(const lv_point_t *point) {
    for (unsigned i = 0; i < KEY_COUNT; ++i) {
        lv_area_t area;
        key_area(i, &area);
        if (_lv_area_is_point_on(&area, point, LV_RADIUS_CIRCLE)) return (int)i;
    }
    return -1;
}

static void invalidate_key(int index) {
    if (index < 0) return;
    lv_area_t area;
    key_area((unsigned)index, &area);
    lv_obj_invalidate_area(pad, &area);
}

static void draw_keys(lv_event_t *event) {
    lv_draw_ctx_t *context = lv_event_get_draw_ctx(event);
    const lv_font_t *font = CHRONVS_UI_CONTROL_FONT;
    for (unsigned i = 0; i < KEY_COUNT; ++i) {
        lv_area_t area;
        key_area(i, &area);
        lv_area_t visible;
        if (!_lv_area_intersect(&visible, &area, context->clip_area)) continue;
        const bool pressed = (int)i == pressed_key, accent = keys[i].accent;
        lv_draw_rect_dsc_t rect;
        lv_draw_rect_dsc_init(&rect);
        rect.radius = LV_RADIUS_CIRCLE;
        rect.bg_color = lv_color_hex(accent ? (pressed ? 0xD9A442 : CHRONVS_UI_ACCENT)
                                            : (pressed ? 0x5E6C5D : CHRONVS_UI_SURFACE));
#ifndef CHRONVS_COMPACT_C3
        rect.border_width = 1;
        rect.border_color = lv_color_hex(accent ? CHRONVS_UI_ACCENT : CHRONVS_UI_TEXT_DIM);
#endif
        lv_draw_rect(context, &rect, &area);
        lv_draw_label_dsc_t text;
        lv_draw_label_dsc_init(&text);
        text.font = font;
        text.color = lv_color_hex(accent ? CHRONVS_UI_PANEL : CHRONVS_UI_TEXT);
        text.align = LV_TEXT_ALIGN_CENTER;
        lv_area_t line = area;
        line.y1 += (lv_area_get_height(&area) - lv_font_get_line_height(font)) / 2;
        line.y2 = line.y1 + lv_font_get_line_height(font) - 1;
        lv_draw_label(context, &text, &line, keys[i].label, NULL);
    }
}

static void pad_event(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    lv_indev_t *indev = lv_indev_get_act();
    if (!indev) return;
    lv_point_t point;
    lv_indev_get_point(indev, &point);
    if (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING) {
        /* A recognized swipe owns the contact; the key it started on lets go. */
        const int key = input.consumed ? -1 : key_at(&point);
        if (key != pressed_key) {
            invalidate_key(pressed_key);
            pressed_key = key;
            invalidate_key(pressed_key);
        }
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        const int key = pressed_key;
        invalidate_key(pressed_key);
        pressed_key = -1;
        if (code == LV_EVENT_RELEASED && key >= 0 && !input.consumed &&
            !chronvs_system_ui_display_is_off() && key_at(&point) == key)
            press_key(&keys[key]);
    }
}

static void draw_icon(lv_event_t *event) {
    lv_area_t area;
    lv_obj_get_coords(lv_event_get_target(event), &area);
    const int x = area.x1 + (lv_area_get_width(&area) - CHRONVS_PX(36)) / 2;
    const int y = area.y1 + (lv_area_get_height(&area) - CHRONVS_PX(36)) / 2;
    lv_draw_ctx_t *context = lv_event_get_draw_ctx(event);
    /* Open mathematical marks give this app a silhouette unlike a page. */
    static const lv_point_t strokes[][2] = {
        {{1, 8}, {15, 8}}, {{8, 1}, {8, 15}},       /* + */
        {{23, 8}, {35, 8}},                        /* - */
        {{3, 25}, {13, 35}}, {{3, 35}, {13, 25}},  /* x */
        {{23, 26}, {35, 26}}, {{23, 33}, {35, 33}},/* = */
    };
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.width = CHRONVS_PX(3);
    line.round_start = line.round_end = true;
    for (unsigned i = 0; i < sizeof(strokes) / sizeof(strokes[0]); ++i) {
        line.color = lv_color_hex(i < 2 || i >= 5 ? CHRONVS_UI_ACCENT : CHRONVS_UI_TEXT);
        lv_point_t start = {x + CHRONVS_PX(strokes[i][0].x), y + CHRONVS_PX(strokes[i][0].y)};
        lv_point_t end = {x + CHRONVS_PX(strokes[i][1].x), y + CHRONVS_PX(strokes[i][1].y)};
        lv_draw_line(context, &line, &start, &end);
    }
}

static void create_icon(lv_obj_t *parent) {
    lv_obj_add_event_cb(parent, draw_icon, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_invalidate(parent);
}

static void back(void) {
    chronvs_app_open("apps");
}

static lv_obj_t *create(lv_obj_t *parent) {
    lv_obj_t *root = lv_obj_create(parent);
    chronvs_Relogio_surface(root);

    display = chronvs_Relogio_label(root, "0", 44, CHRONVS_FONT_24);
    lv_obj_set_width(display, CHRONVS_PX(240));
    lv_obj_set_height(display, CHRONVS_PX(29));
    lv_obj_align(display, LV_ALIGN_TOP_MID, 0, CHRONVS_PX(44));
    lv_obj_set_style_text_align(display, LV_TEXT_ALIGN_RIGHT, 0);
    lv_label_set_long_mode(display, LV_LABEL_LONG_CLIP);

    pad = lv_obj_create(root);
    lv_obj_remove_style_all(pad);
    lv_obj_set_size(pad, lv_pct(100), lv_pct(100));
    lv_obj_add_flag(pad, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_clear_flag(pad, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(pad, draw_keys, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_add_event_cb(pad, pad_event, LV_EVENT_ALL, NULL);
    chronvs_ui_app_input_bind(root, &input);
    return root;
}

static void show(void) {
    pressed_key = -1;
    expression[0] = 0;
    calculation_error = NULL;
    evaluated = false;
    input.consumed = false;
    update_display();
}

const chronvs_app_t chronvs_calculator_app = {
    .id = "calculator",
    .name = "Calculadora",
    .create_icon = create_icon,
    .launcher_visible = true,
    .create = create,
    .on_show = show,
    .on_hide = NULL,
};

CHRONVS_REGISTER_APP(chronvs_calculator_app)
