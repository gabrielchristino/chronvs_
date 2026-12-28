/* Text composer on the compact C3: title, counter, text box, multi-tap
 * keyboard (letters, symbols) and the paged emoji panel. Used by the
 * notification reply and by chronvs_notification_view_compose(). */
#include "c3/text_composer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "c3/emoji_font.h"
#include "c3/emoji_order.h"
#include "core/Notas_text.h"
#include "ui/Notas_font.h"
#include "ui/Relogio_widgets.h"
#include "ui/app_input.h"
#include "ui/control_style.h"
#include "ui/system_ui.h"

static lv_obj_t *text, *status, *keyboard, *emoji_panel;
static Notas_editor_t *const editor = &Notas_shared_editor;
static bool symbols, dragged;
static lv_point_t text_start;
static unsigned char_limit = 120;
static const char *empty_message = "";
static const char *(*submit_cb)(const char *text);
static void (*back_cb)(void);

static void on_back(void);
static chronvs_ui_app_input_t input = {.back = on_back};
/* The text box scrolls vertically; right swipes still go back. */
static chronvs_ui_app_input_t scroll_input = {.back = on_back};
static chronvs_ui_app_input_t emoji_input = {.back = on_back};

/* Each handler checks only the state bound to its own objects: a swipe that
 * closed the emoji panel leaves emoji_input.consumed set until that panel is
 * pressed again, and must not block the keyboard that comes back. */
static bool ignored(const chronvs_ui_app_input_t *state) {
    return state->consumed || chronvs_system_ui_display_is_off();
}

/* The editor is shared with Notas and Lembretes. The composer keeps nothing
 * when it gives the editor away: it starts again from blank text. */
static void release_editor(void) {}
static void own_editor(void) {
    if (!Notas_editor_claim(release_editor)) Notas_editor_load(editor, "");
}

static void forget(lv_event_t *event) {
    (void)event;
    text = status = keyboard = emoji_panel = NULL;
}

/* One centered line, truncated with dots. */
static lv_obj_t *label(lv_obj_t *page, const char *caption, int y) {
    return chronvs_Relogio_text(page, caption, y, 230, &chronvs_Notas_font, LV_LABEL_LONG_DOT);
}

/* ---- Keyboard (same layout and multi-tap editor as Notas/Lembretes) --- */

static void update_text(void) {
    lv_textarea_set_text(text, editor->text);
    lv_textarea_set_cursor_pos(text, editor->cursor);
    lv_label_set_text_fmt(status, "%u / %u", Notas_text_length(editor->text), char_limit);
    static const char *letters[] = {"ab", "cd", "ef", "gh", "ij", "kl", "mn", "op", "qr", "st", "uv", "wx", "yz"};
    static const char *upper[] = {"AB", "CD", "EF", "GH", "IJ", "KL", "MN", "OP", "QR", "ST", "UV", "WX", "YZ"};
    static const char *marks[] = {".,", "?!", ":;", "\"'", "()", "[]", "{}", "<>", "+-=", "*/\\", "_@", "#$%", "&|~^`"};
    const bool shift = editor->shift || (editor->pending_key >= 0 && editor->pending_shift);
    for (unsigned i = 0; i < 13; ++i) {
        lv_obj_t *key = lv_obj_get_child(keyboard, i);
        lv_obj_t *caption = lv_obj_get_child(key, 0);
        lv_label_set_text(caption, symbols ? marks[i] : shift ? upper[i] : letters[i]);
        lv_obj_set_style_text_font(caption, symbols ? CHRONVS_FONT_12 : CHRONVS_FONT_18, 0);
        lv_obj_align(caption, !symbols && i >= 3 ? LV_ALIGN_TOP_MID : LV_ALIGN_CENTER, 0,
                     CHRONVS_PX(!symbols && i >= 3 ? 3 : 0));
        char digit[2] = {i == 12 ? '0' : '1' + (int)i - 3, 0};
        lv_obj_t *sub = lv_obj_get_child(key, 1);
        lv_label_set_text(sub, !symbols && i >= 3 ? digit : "");
        lv_obj_align(sub, LV_ALIGN_BOTTOM_MID, 0, CHRONVS_PX(-3));
    }
    lv_obj_t *shift_key = lv_obj_get_child(keyboard, 13);
    if (shift) lv_obj_add_state(shift_key, LV_STATE_CHECKED);
    else lv_obj_clear_state(shift_key, LV_STATE_CHECKED);
    lv_label_set_text(lv_obj_get_child(lv_obj_get_child(keyboard, 19), 0), symbols ? "abc" : "#+=");
}

static void submit(void) {
    own_editor();
    Notas_editor_confirm(editor);
    if (!editor->text[strspn(editor->text, " ")]) {
        lv_label_set_text(status, empty_message);
        return;
    }
    /* NULL: accepted; the host may already have deleted this screen. */
    const char *problem = submit_cb(editor->text);
    if (problem && status) lv_label_set_text(status, problem);
}

static void emoji_show(bool open);

static bool room_for_one_more(void) {
    if (Notas_text_length(editor->text) < char_limit) return true;
    lv_label_set_text_fmt(status, "Limite de %u caracteres", char_limit);
    return false;
}

static void key_event(lv_event_t *event) {
    const unsigned key = (uintptr_t)lv_event_get_user_data(event);
    const lv_event_code_t code = lv_event_get_code(event);
    if (code != LV_EVENT_SHORT_CLICKED && !(key == 31 && code == LV_EVENT_LONG_PRESSED_REPEAT)) return;
    if (ignored(&input)) return;
    if (key == 33) { submit(); return; }
    if (key == 35) { emoji_show(true); return; }
    own_editor();
    if (key == 30) Notas_editor_shift(editor);
    else if (key == 31) Notas_editor_backspace(editor);
    else if (key == 34) { Notas_editor_confirm(editor); symbols = !symbols; }
    else {
        const unsigned group = symbols && key < 13 ? key + Notas_SYMBOL_FIRST : key;
        if ((key == 32 || editor->pending_key != (int)group || lv_tick_elaps(editor->last_tap) >= Notas_TAP_MS) &&
            !room_for_one_more()) return;
        if (key == 32) Notas_editor_insert(editor, " ");
        else Notas_editor_key(editor, group, lv_tick_get());
    }
    update_text();
}

static lv_obj_t *key(const char *caption, int x, int y, unsigned id) {
    lv_obj_t *obj = lv_btn_create(keyboard);
    chronvs_ui_style_control(obj, id >= 30);
    lv_obj_set_pos(obj, CHRONVS_PX(x), CHRONVS_PX(y));
    lv_obj_set_size(obj, CHRONVS_PX(44), CHRONVS_PX(44));
    lv_obj_add_event_cb(obj, key_event, LV_EVENT_ALL, (void *)(uintptr_t)id);
    lv_obj_t *caption_obj = lv_label_create(obj);
    lv_obj_set_style_text_font(caption_obj, CHRONVS_FONT_14, 0);
    lv_label_set_text(caption_obj, caption);
    lv_obj_center(caption_obj);
    return obj;
}

/* ---- Emoji panel: replaces the keyboard. One object draws a 4 x 3 grid,
 * "abc" plus 11 emoji per page; taps insert, vertical swipes turn pages
 * (up: next), abc or a right swipe returns to the letters. The emoji used
 * come first (c3/emoji_order.c). A single object instead of styled buttons
 * keeps the LVGL heap peak low. ----------------------------------------- */

enum { EMOJI_COLUMNS = 4, EMOJI_ROWS = 3, EMOJI_PER_PAGE = EMOJI_COLUMNS * EMOJI_ROWS - 1,
       EMOJI_PAGES = (CHRONVS_EMOJI_COUNT + EMOJI_PER_PAGE - 1) / EMOJI_PER_PAGE, EMOJI_CELL = 56 };
static unsigned emoji_page;
static void emoji_turn(int direction);
static lv_point_t emoji_start;
static bool emoji_turned;

static void emoji_cell_area(unsigned cell, lv_area_t *area) {
    lv_area_t panel;
    lv_obj_get_coords(emoji_panel, &panel);
    const lv_coord_t size = CHRONVS_PX(48), step = CHRONVS_PX(EMOJI_CELL);
    area->x1 = panel.x1 + (lv_coord_t)(cell % EMOJI_COLUMNS) * step;
    area->y1 = panel.y1 + (lv_coord_t)(cell / EMOJI_COLUMNS) * step;
    area->x2 = area->x1 + size - 1;
    area->y2 = area->y1 + size - 1;
}

static void emoji_draw(lv_event_t *event) {
    lv_draw_ctx_t *draw = lv_event_get_draw_ctx(event);
    lv_area_t cell;
    emoji_cell_area(0, &cell);
    lv_draw_rect_dsc_t frame;
    lv_draw_rect_dsc_init(&frame);
    frame.radius = LV_RADIUS_CIRCLE;
    frame.bg_opa = LV_OPA_TRANSP;
    frame.border_color = lv_color_hex(CHRONVS_UI_OUTLINE);
    frame.border_width = CHRONVS_PX(2);
    lv_draw_rect(draw, &frame, &cell);
    lv_draw_label_dsc_t text;
    lv_draw_label_dsc_init(&text);
    text.font = CHRONVS_FONT_14;
    text.color = lv_color_hex(CHRONVS_UI_TEXT);
    text.align = LV_TEXT_ALIGN_CENTER;
    char caption[16];
    snprintf(caption, sizeof(caption), "abc\n%u/%u", emoji_page + 1, (unsigned)EMOJI_PAGES);
    lv_area_t text_area = cell;
    text_area.y1 += CHRONVS_PX(8);
    lv_draw_label(draw, &text, &text_area, caption, NULL);
    lv_draw_img_dsc_t image;
    lv_draw_img_dsc_init(&image);
    for (unsigned slot = 0; slot < EMOJI_PER_PAGE; ++slot) {
        const lv_img_dsc_t *src =
            chronvs_emoji_picker_image(chronvs_emoji_order_at(emoji_page * EMOJI_PER_PAGE + slot));
        if (!src) break;
        emoji_cell_area(slot + 1, &cell);
        const lv_coord_t inset_x = (lv_area_get_width(&cell) - src->header.w) / 2;
        const lv_coord_t inset_y = (lv_area_get_height(&cell) - src->header.h) / 2;
        lv_area_t at = {cell.x1 + inset_x, cell.y1 + inset_y,
                        cell.x1 + inset_x + src->header.w - 1, cell.y1 + inset_y + src->header.h - 1};
        lv_draw_img(draw, &image, &at, src);
    }
}

static void emoji_turn(int direction) {
    const int next = (int)emoji_page + direction;
    if (next < 0 || next >= EMOJI_PAGES) return;
    emoji_page = (unsigned)next;
    lv_obj_invalidate(emoji_panel);
}

/* The grid is only ~168 reference px tall: page turns use a shorter drag
 * (40 px) than the app-wide 80 px gesture, or short swipes would be lost. */
static void emoji_drag(lv_event_t *event) {
    lv_indev_t *indev = lv_indev_get_act();
    if (!indev) return;
    lv_point_t p;
    lv_indev_get_point(indev, &p);
    if (lv_event_get_code(event) == LV_EVENT_PRESSED) {
        emoji_start = p;
        emoji_turned = false;
        return;
    }
    if (emoji_turned || emoji_input.consumed) return;
    const int dx = abs(p.x - emoji_start.x), dy = p.y - emoji_start.y;
    if (abs(dy) > CHRONVS_PX(40) && abs(dy) > dx + CHRONVS_PX(10)) {
        emoji_turned = true;
        lv_indev_wait_release(indev);
        emoji_turn(dy < 0 ? 1 : -1);
    }
}

static void emoji_clicked(lv_event_t *event) {
    (void)event;
    if (emoji_turned || ignored(&emoji_input)) return;
    lv_indev_t *indev = lv_indev_get_act();
    if (!indev) return;
    lv_point_t p;
    lv_indev_get_point(indev, &p);
    lv_area_t panel;
    lv_obj_get_coords(emoji_panel, &panel);
    const lv_coord_t step = CHRONVS_PX(EMOJI_CELL);
    const int column = (p.x - panel.x1) / step, row = (p.y - panel.y1) / step;
    if (column < 0 || column >= EMOJI_COLUMNS || row < 0 || row >= EMOJI_ROWS) return;
    const unsigned cell = (unsigned)(row * EMOJI_COLUMNS + column);
    if (!cell) { emoji_show(false); return; }
    const unsigned index = chronvs_emoji_order_at(emoji_page * EMOJI_PER_PAGE + cell - 1);
    const uint32_t code = chronvs_emoji_code(index);
    if (!code) return;
    char utf8[5] = {0};
    if (code >= 0x10000) {
        utf8[0] = (char)(0xF0 | (code >> 18)); utf8[1] = (char)(0x80 | ((code >> 12) & 0x3F));
        utf8[2] = (char)(0x80 | ((code >> 6) & 0x3F)); utf8[3] = (char)(0x80 | (code & 0x3F));
    } else {
        utf8[0] = (char)(0xE0 | (code >> 12)); utf8[1] = (char)(0x80 | ((code >> 6) & 0x3F));
        utf8[2] = (char)(0x80 | (code & 0x3F));
    }
    own_editor();
    if (room_for_one_more()) {
        Notas_editor_insert(editor, utf8);
        chronvs_emoji_order_use(index);
    }
    update_text();
}

/* Also when the host deletes the page with the panel open. */
static void emoji_deleted(lv_event_t *event) {
    (void)event;
    chronvs_emoji_order_close();
}

static void emoji_show(bool open) {
    own_editor();
    Notas_editor_confirm(editor);
    if (emoji_panel) { lv_obj_del(emoji_panel); emoji_panel = NULL; }
    if (!open) { lv_obj_clear_flag(keyboard, LV_OBJ_FLAG_HIDDEN); update_text(); return; }
    lv_obj_add_flag(keyboard, LV_OBJ_FLAG_HIDDEN);
    emoji_page = 0;
    emoji_input.consumed = false;
    chronvs_emoji_order_open();
    emoji_panel = lv_obj_create(lv_obj_get_parent(keyboard));
    lv_obj_remove_style_all(emoji_panel);
    lv_obj_set_pos(emoji_panel, CHRONVS_PX(94), CHRONVS_PX(206));
    /* As emoji_cell_area() places the cells: rounding once would cut the last. */
    lv_obj_set_size(emoji_panel, CHRONVS_PX(EMOJI_CELL) * (EMOJI_COLUMNS - 1) + CHRONVS_PX(48),
                    CHRONVS_PX(EMOJI_CELL) * (EMOJI_ROWS - 1) + CHRONVS_PX(48));
    lv_obj_add_flag(emoji_panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(emoji_panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(emoji_panel, emoji_draw, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_add_event_cb(emoji_panel, emoji_drag, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(emoji_panel, emoji_drag, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(emoji_panel, emoji_clicked, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_add_event_cb(emoji_panel, emoji_deleted, LV_EVENT_DELETE, NULL);
    chronvs_ui_app_input_bind(emoji_panel, &emoji_input);
}

static void text_event(lv_event_t *event) {
    lv_indev_t *indev = lv_indev_get_act();
    if (!indev) return;
    lv_point_t p;
    lv_indev_get_point(indev, &p);
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSED) { text_start = p; dragged = false; }
    if (code == LV_EVENT_PRESSING && (abs(p.x - text_start.x) > 10 || abs(p.y - text_start.y) > 10)) dragged = true;
    if (code == LV_EVENT_RELEASED && !dragged) {
        own_editor();
        lv_obj_t *caption = lv_textarea_get_label(text);
        lv_area_t a;
        lv_obj_get_coords(caption, &a);
        lv_point_t relative = {p.x - a.x1, p.y - a.y1};
        Notas_editor_move(editor, lv_label_get_letter_on(caption, &relative));
        update_text();
    }
}

void chronvs_text_composer_create(lv_obj_t *page, const char *title, unsigned limit,
                                  const char *empty, const char *(*on_submit)(const char *text),
                                  void (*on_back)(void)) {
    char_limit = limit ? limit : 120;
    empty_message = empty;
    submit_cb = on_submit;
    back_cb = on_back;
    symbols = false;
    input.consumed = scroll_input.consumed = emoji_input.consumed = false;
    label(page, title, 48);
    status = label(page, "", 76);
    text = lv_textarea_create(page);
    lv_obj_remove_style_all(text);
    lv_obj_set_pos(text, CHRONVS_PX(66), CHRONVS_PX(108));
    lv_obj_set_size(text, CHRONVS_PX(280), CHRONVS_PX(84));
    lv_obj_set_style_pad_all(text, CHRONVS_PX(6), 0);
    lv_obj_set_style_text_font(text, &chronvs_Notas_font, 0);
    lv_obj_set_style_text_color(text, lv_color_hex(CHRONVS_UI_TEXT), 0);
    lv_obj_set_style_border_width(text, CHRONVS_PX(1), 0);
    lv_obj_set_style_border_color(text, lv_color_hex(CHRONVS_UI_SURFACE), 0);
    lv_obj_set_style_border_width(text, CHRONVS_PX(2), LV_PART_CURSOR);
    lv_obj_set_style_border_side(text, LV_BORDER_SIDE_LEFT, LV_PART_CURSOR);
    lv_obj_set_style_border_color(text, lv_color_hex(CHRONVS_UI_ACCENT), LV_PART_CURSOR);
    lv_obj_set_style_anim_time(text, 0, LV_PART_CURSOR);
    lv_textarea_set_cursor_click_pos(text, false);
    lv_obj_set_scroll_dir(text, LV_DIR_VER);
    lv_obj_add_event_cb(text, text_event, LV_EVENT_ALL, NULL);
    chronvs_ui_app_input_bind(text, &scroll_input);
    keyboard = lv_obj_create(page);
    lv_obj_remove_style_all(keyboard);
    lv_obj_set_pos(keyboard, CHRONVS_PX(54), CHRONVS_PX(204));
    lv_obj_set_size(keyboard, CHRONVS_PX(304), CHRONVS_PX(188));
    lv_obj_clear_flag(keyboard, LV_OBJ_FLAG_SCROLLABLE);
    for (unsigned i = 0; i < 13; ++i) {
        lv_obj_t *obj = key("", (i / 6 == 2 ? 26 : 0) + (i % 6) * 52, (i / 6) * 48, i);
        lv_obj_t *sub = lv_label_create(obj);
        lv_obj_set_style_text_font(sub, CHRONVS_FONT_12, 0);
    }
    key(LV_SYMBOL_UP, 78, 96, 30);
    key(".,?!", 130, 96, 13);
    key("@#&", 182, 96, 14);
    key(LV_SYMBOL_BACKSPACE, 234, 96, 31);
    key("_", 52, 144, 32);
    key(LV_SYMBOL_OK, 156, 144, 33);
    key("#+=", 208, 144, 34);
    /* Child 20, after the keys update_text() addresses by index. */
    lv_obj_t *smile = key("\xF0\x9F\x98\x80", 104, 144, 35);
    lv_obj_set_style_text_font(lv_obj_get_child(smile, 0), &chronvs_Notas_font, 0);
    chronvs_ui_app_input_bind(keyboard, &input);
    /* The host deletes the page; forget every object with it. */
    lv_obj_add_event_cb(keyboard, forget, LV_EVENT_DELETE, NULL);
    own_editor();
    update_text();
}

bool chronvs_text_composer_close_emoji(void) {
    if (!emoji_panel) return false;
    emoji_show(false);
    return true;
}

static void on_back(void) {
    if (chronvs_text_composer_close_emoji()) return;
    if (back_cb) back_cb();
}

void chronvs_text_composer_load(const char *initial) {
    Notas_editor_claim(release_editor);
    Notas_editor_load(editor, initial ? initial : "");
}

void chronvs_text_composer_poll(void) {
    if (keyboard && Notas_editor_owned(release_editor) && Notas_editor_expire(editor, lv_tick_get())) update_text();
}
