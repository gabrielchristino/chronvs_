/* Phone notifications on the compact C3: arrival card, unread list after
 * waking, shared list/detail/reply viewer. */
#include "c3/phone_notification_ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "c3/emoji_font.h"
#include "c3/phone_call.h"
#include "c3/phone_time.h"
#include "core/Notas_text.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "services/Relogio_service.h"
#include "services/phone_calendar.h"
#include "services/phone_notifications.h"
#include "ui/Notas_font.h"
#include "ui/Relogio_widgets.h"
#include "ui/app_input.h"
#include "ui/arc_list.h"
#include "ui/system_ui.h"

static const char *TAG = "chronvs_notify_ui";
enum { REPLY_CHARS = 120, CARD_MS = 15000 };

/* ---- Shared viewer ---------------------------------------------------- */

typedef enum { LIST, DETAIL, REPLY } view_t;
static lv_obj_t *host, *page, *text, *status, *keyboard, *emoji_panel;
static view_t view, top;
static bool unread_only, symbols, dragged, reply_queued;
static int32_t ids[CHRONVS_PHONE_NOTIFICATION_LIMIT], draft_id = -1;
static unsigned id_count;
static chronvs_phone_notification_t current;
/* Main-task scratch copy for list rows and the arrival card (off the stack). */
static chronvs_phone_notification_t scratch;
static void (*close_cb)(void);
static uint32_t shown_revision;
static chronvs_reply_state_t shown_reply;
static Notas_editor_t editor;
static lv_point_t text_start;
static chronvs_arc_list_t arc;
static lv_timer_t *view_timer;
static void back(void);
static void rebuild(void);
static void finish(void);
static chronvs_ui_app_input_t input = {.back = back};
/* Standalone editor (chronvs_notification_view_compose); NULL: reply mode. */
static const char *(*compose_done)(const char *text);
static char compose_title[80];
static unsigned char_limit = REPLY_CHARS;
/* Scrolling areas own vertical drags; right swipes still go back. */
static chronvs_ui_app_input_t scroll_input = {.back = back};

static bool touch_consumed(void) {
    return input.consumed || scroll_input.consumed || chronvs_system_ui_display_is_off();
}

static void badge_of(const char *source, char *badge, size_t size) {
    const unsigned char first = (unsigned char)source[0];
    size_t length = !first ? 0 : first < 0x80 ? 1 : first >= 0xf0 ? 4 : first >= 0xe0 ? 3 : 2;
    if (!length || length >= size || strlen(source) < length) {
        snprintf(badge, size, "%s", LV_SYMBOL_BELL);
        return;
    }
    memcpy(badge, source, length);
    badge[length] = '\0';
    if (length == 1 && badge[0] >= 'a' && badge[0] <= 'z') badge[0] -= 'a' - 'A';
}

static void when_of(const chronvs_phone_notification_t *m, char *out, size_t size) {
    if (m->hour < 24) snprintf(out, size, "%s  %02u:%02u", m->source, m->hour, m->minute);
    else snprintf(out, size, "%s", m->source);
}

static lv_obj_t *label(const char *caption, int y, int width, const lv_font_t *font) {
    lv_obj_t *obj = chronvs_Relogio_label(page, caption, y, font);
    lv_obj_set_width(obj, CHRONVS_PX(width));
    lv_obj_set_style_text_align(obj, LV_TEXT_ALIGN_CENTER, 0);
    /* One line by default; LONG_DOT needs a fixed height to truncate. */
    lv_obj_set_height(obj, lv_font_get_line_height(font));
    lv_label_set_long_mode(obj, LV_LABEL_LONG_DOT);
    return obj;
}

/* ---- Delete: drag right to left on a row or on the detail ------------- */

static lv_point_t delete_start;
static int32_t delete_id;

static void delete_now(void *unused) {
    (void)unused;
    if (!page) return;
    chronvs_phone_notifications_delete(delete_id);
    ESP_LOGI(TAG, "Notification %ld deleted on the watch", (long)delete_id);
    unsigned kept = 0;
    for (unsigned i = 0; i < id_count; ++i)
        if (ids[i] != delete_id) ids[kept++] = ids[i];
    id_count = kept;
    if (view == DETAIL && top == DETAIL) { finish(); return; }
    if (unread_only && !id_count) { finish(); return; }
    view = LIST;
    rebuild();
}

static void delete_event(lv_event_t *event) {
    if (lv_event_get_target(event) != lv_event_get_current_target(event)) return;
    lv_indev_t *indev = lv_indev_get_act();
    if (!indev) return;
    lv_point_t p;
    lv_indev_get_point(indev, &p);
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSED) delete_start = p;
    else if (code == LV_EVENT_PRESSING && !touch_consumed()) {
        const int dx = delete_start.x - p.x, dy = abs(p.y - delete_start.y);
        if (dx > CHRONVS_PX(80) && dx > dy + CHRONVS_PX(20)) {
            /* Mirror of the back gesture; consume the contact so no tap follows. */
            scroll_input.consumed = input.consumed = true;
            lv_indev_wait_release(indev);
            delete_id = (int32_t)(intptr_t)lv_event_get_user_data(event);
            lv_async_call(delete_now, NULL); /* The row is deleted with its page. */
        }
    }
}

static void bind_delete(lv_obj_t *obj, int32_t id) {
    lv_obj_add_event_cb(obj, delete_event, LV_EVENT_PRESSED, (void *)(intptr_t)id);
    lv_obj_add_event_cb(obj, delete_event, LV_EVENT_PRESSING, (void *)(intptr_t)id);
}

static void open_row(lv_event_t *event) {
    if (touch_consumed()) return;
    if (!chronvs_phone_notifications_get((int32_t)(intptr_t)lv_event_get_user_data(event), &current)) return;
    view = DETAIL;
    rebuild();
}

static void start_reply(lv_event_t *event) {
    (void)event;
    if (touch_consumed()) {
        ESP_LOGI(TAG, "Reply tap ignored (gesture)");
        return;
    }
    ESP_LOGI(TAG, "Reply keyboard for notification %ld", (long)current.id);
    if (draft_id != current.id) {
        Notas_editor_load(&editor, "");
        draft_id = current.id;
    }
    symbols = false;
    view = REPLY;
    rebuild();
}

static void list_page(void) {
    lv_obj_t *list = chronvs_arc_list_create(&arc, page);
    unsigned rows = 0;
    for (unsigned i = 0; i < id_count; ++i) {
        if (!chronvs_phone_notifications_get(ids[i], &scratch)) continue;
        char badge[8];
        badge_of(scratch.source, badge, sizeof(badge));
        lv_obj_t *row = chronvs_arc_list_add(&arc, badge, scratch.title[0] ? scratch.title : scratch.source, scratch.body,
                                             scratch.unread, open_row, scratch.id);
        if (row) bind_delete(row, scratch.id);
        ++rows;
    }
    chronvs_arc_list_finish(&arc);
    if (!rows) label("Nenhuma notificação", 196, 260, &chronvs_Notas_font);
    chronvs_ui_app_input_bind(list, &scroll_input);
}

static void detail_page(void) {
    chronvs_phone_notifications_mark_read(current.id);
    char header[80];
    when_of(&current, header, sizeof(header));
    lv_obj_t *source = label(header, 52, 230, &chronvs_Notas_font);
    lv_obj_set_style_text_color(source, lv_color_hex(CHRONVS_UI_ACCENT), 0);
    label(current.title, 84, 270, &chronvs_Notas_font);
    lv_obj_t *box = lv_obj_create(page);
    lv_obj_remove_style_all(box);
    const bool answerable = chronvs_phone_notifications_reply_target(current.id) >= 0;
    lv_obj_set_size(box, CHRONVS_PX(290), CHRONVS_PX(answerable ? 168 : 214));
    lv_obj_align(box, LV_ALIGN_TOP_MID, 0, CHRONVS_PX(118));
    lv_obj_set_scroll_dir(box, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(box, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_flag(box, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *body = lv_label_create(box);
    lv_label_set_text(body, current.body);
    lv_obj_set_width(body, lv_pct(100));
    lv_label_set_long_mode(body, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(body, &chronvs_Notas_font, 0);
    lv_obj_set_style_text_align(body, LV_TEXT_ALIGN_CENTER, 0);
    chronvs_ui_app_input_bind(box, &scroll_input);
    bind_delete(box, current.id);
    bind_delete(page, current.id);
    if (current.reply && !answerable) {
        lv_obj_t *done = label("Respondida", 312, 220, &chronvs_Notas_font);
        lv_obj_set_style_text_color(done, lv_color_hex(CHRONVS_UI_TEXT_DIM), 0);
    }
    if (answerable)
        chronvs_ui_app_input_bind(chronvs_Relogio_action(page, "Responder", 0, 296, CHRONVS_UI_ACTION_WIDTH,
                                                         false, start_reply, 0), &input);
    status = label("", 358, 220, &chronvs_Notas_font);
    shown_reply = CHRONVS_REPLY_IDLE;
}

/* ---- Reply keyboard (same layout and editor as Notas/Lembretes) ------- */

static void update_text(void) {
    lv_textarea_set_text(text, editor.text);
    lv_textarea_set_cursor_pos(text, editor.cursor);
    lv_label_set_text_fmt(status, "%u / %u", Notas_text_length(editor.text), char_limit);
    static const char *letters[] = {"ab", "cd", "ef", "gh", "ij", "kl", "mn", "op", "qr", "st", "uv", "wx", "yz"};
    static const char *upper[] = {"AB", "CD", "EF", "GH", "IJ", "KL", "MN", "OP", "QR", "ST", "UV", "WX", "YZ"};
    static const char *marks[] = {".,", "?!", ":;", "\"'", "()", "[]", "{}", "<>", "+-=", "*/\\", "_@", "#$%", "&|~^`"};
    const bool shift = editor.shift || (editor.pending_key >= 0 && editor.pending_shift);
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

static void send_reply(void) {
    Notas_editor_confirm(&editor);
    if (!editor.text[strspn(editor.text, " ")]) {
        lv_label_set_text(status, compose_done ? "Escreva o texto" : "Escreva a resposta");
        return;
    }
    if (compose_done) {
        const char *problem = compose_done(editor.text);
        if (problem) lv_label_set_text(status, problem);
        else finish();
        return;
    }
    const int32_t target = chronvs_phone_notifications_reply_target(current.id);
    if (target < 0) { lv_label_set_text(status, "Já respondida"); return; }
    if (!chronvs_c3_phone_reply(target, editor.text)) {
        lv_label_set_text(status, "Aguarde o envio anterior");
        return;
    }
    chronvs_phone_notifications_mark_replied(target);
    ESP_LOGI(TAG, "Reply queued for notification %ld via %ld", (long)current.id, (long)target);
    reply_queued = true;
    draft_id = -1;
    view = DETAIL;
    rebuild();
}

static void emoji_show(bool open);

static bool room_for_one_more(void) {
    if (Notas_text_length(editor.text) < char_limit) return true;
    lv_label_set_text_fmt(status, "Limite de %u caracteres", char_limit);
    return false;
}

static void key_event(lv_event_t *event) {
    const unsigned key = (uintptr_t)lv_event_get_user_data(event);
    const lv_event_code_t code = lv_event_get_code(event);
    if (code != LV_EVENT_SHORT_CLICKED && !(key == 31 && code == LV_EVENT_LONG_PRESSED_REPEAT)) return;
    if (touch_consumed()) return;
    if (key == 33) { send_reply(); return; }
    if (key == 35) { emoji_show(true); return; }
    if (key == 30) Notas_editor_shift(&editor);
    else if (key == 31) Notas_editor_backspace(&editor);
    else if (key == 34) { Notas_editor_confirm(&editor); symbols = !symbols; }
    else {
        const unsigned group = symbols && key < 13 ? key + Notas_SYMBOL_FIRST : key;
        if ((key == 32 || editor.pending_key != (int)group || lv_tick_elaps(editor.last_tap) >= Notas_TAP_MS) &&
            !room_for_one_more()) return;
        if (key == 32) Notas_editor_insert(&editor, " ");
        else Notas_editor_key(&editor, group, lv_tick_get());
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
 * (up: next), abc or a right swipe returns to the letters. A single object
 * instead of 53 styled buttons keeps the LVGL heap peak low. ------------ */

enum { EMOJI_COLUMNS = 4, EMOJI_ROWS = 3, EMOJI_PER_PAGE = EMOJI_COLUMNS * EMOJI_ROWS - 1,
       EMOJI_PAGES = (CHRONVS_EMOJI_COUNT + EMOJI_PER_PAGE - 1) / EMOJI_PER_PAGE, EMOJI_CELL = 56 };
static unsigned emoji_page;
static void emoji_turn(int direction);
static chronvs_ui_app_input_t emoji_input = {.back = back};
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
        const lv_img_dsc_t *src = chronvs_emoji_picker_image(emoji_page * EMOJI_PER_PAGE + slot);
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
    if (emoji_turned || emoji_input.consumed || touch_consumed()) return;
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
    const uint32_t code = chronvs_emoji_code(emoji_page * EMOJI_PER_PAGE + cell - 1);
    if (!code) return;
    char utf8[5] = {0};
    if (code >= 0x10000) {
        utf8[0] = (char)(0xF0 | (code >> 18)); utf8[1] = (char)(0x80 | ((code >> 12) & 0x3F));
        utf8[2] = (char)(0x80 | ((code >> 6) & 0x3F)); utf8[3] = (char)(0x80 | (code & 0x3F));
    } else {
        utf8[0] = (char)(0xE0 | (code >> 12)); utf8[1] = (char)(0x80 | ((code >> 6) & 0x3F));
        utf8[2] = (char)(0x80 | (code & 0x3F));
    }
    if (room_for_one_more()) Notas_editor_insert(&editor, utf8);
    update_text();
}

static void emoji_show(bool open) {
    Notas_editor_confirm(&editor);
    if (emoji_panel) { lv_obj_del(emoji_panel); emoji_panel = NULL; }
    if (!open) { lv_obj_clear_flag(keyboard, LV_OBJ_FLAG_HIDDEN); update_text(); return; }
    lv_obj_add_flag(keyboard, LV_OBJ_FLAG_HIDDEN);
    emoji_page = 0;
    emoji_input.consumed = false;
    emoji_panel = lv_obj_create(page);
    lv_obj_remove_style_all(emoji_panel);
    lv_obj_set_pos(emoji_panel, CHRONVS_PX(94), CHRONVS_PX(206));
    lv_obj_set_size(emoji_panel, CHRONVS_PX(EMOJI_CELL * EMOJI_COLUMNS - 8),
                    CHRONVS_PX(EMOJI_CELL * EMOJI_ROWS - 8));
    lv_obj_add_flag(emoji_panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(emoji_panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(emoji_panel, emoji_draw, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_add_event_cb(emoji_panel, emoji_drag, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(emoji_panel, emoji_drag, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(emoji_panel, emoji_clicked, LV_EVENT_SHORT_CLICKED, NULL);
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
        lv_obj_t *caption = lv_textarea_get_label(text);
        lv_area_t a;
        lv_obj_get_coords(caption, &a);
        lv_point_t relative = {p.x - a.x1, p.y - a.y1};
        Notas_editor_move(&editor, lv_label_get_letter_on(caption, &relative));
        update_text();
    }
}

static void reply_page(void) {
    char title[120];
    if (compose_done) snprintf(title, sizeof(title), "%s", compose_title);
    else snprintf(title, sizeof(title), "Responder a %s", current.title[0] ? current.title : current.source);
    label(title, 48, 230, &chronvs_Notas_font);
    status = label("", 76, 230, &chronvs_Notas_font);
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
    update_text();
}

static void rebuild(void) {
    /* The swipe that led here set a "consumed" flag; it belongs to that
     * contact, not to the new page's first tap. */
    input.consumed = scroll_input.consumed = false;
    if (page) lv_obj_del(page);
    page = lv_obj_create(host);
    chronvs_Relogio_surface(page);
    lv_obj_add_flag(page, LV_OBJ_FLAG_CLICKABLE);
    chronvs_ui_app_input_bind(page, &input);
    text = keyboard = status = emoji_panel = NULL;
    /* The page was bound while empty; each page binds its clickable subtrees once. */
    const int64_t started_us = esp_timer_get_time();
    if (view == LIST) list_page();
    else if (view == DETAIL) detail_page();
    else reply_page();
    ESP_LOGI(TAG, "%s page built in %lld ms", view == LIST ? "List" : view == DETAIL ? "Detail" : "Reply",
             (esp_timer_get_time() - started_us) / 1000);
    shown_revision = chronvs_phone_notifications_revision();
}

static void finish(void) {
    if (unread_only)
        for (unsigned i = 0; i < id_count; ++i) chronvs_phone_notifications_mark_read(ids[i]);
    void (*callback)(void) = close_cb;
    chronvs_notification_view_close();
    if (callback) callback();
}

static void back(void) {
    if (view == REPLY && emoji_panel) { emoji_show(false); return; }
    if (view == REPLY && compose_done) { finish(); return; }
    if (view == REPLY) view = DETAIL;
    else if (view == DETAIL && top == LIST) view = LIST;
    else { finish(); return; }
    rebuild();
}

static void view_poll(lv_timer_t *timer) {
    (void)timer;
    if (!page || chronvs_system_ui_display_is_off()) return;
    if (view == REPLY && Notas_editor_expire(&editor, lv_tick_get())) update_text();
    if (view == LIST && shown_revision != chronvs_phone_notifications_revision()) {
        if (!unread_only) id_count = chronvs_phone_notifications_ids(ids, CHRONVS_PHONE_NOTIFICATION_LIMIT, false);
        rebuild();
    }
    if (view == DETAIL && reply_queued && status) {
        const chronvs_reply_state_t state = chronvs_c3_phone_reply_state();
        if (state != shown_reply) {
            shown_reply = state;
            lv_label_set_text(status, state == CHRONVS_REPLY_WAITING ? "Resposta na fila..." :
                state == CHRONVS_REPLY_SENT ? "Resposta enviada" :
                state == CHRONVS_REPLY_EXPIRED ? "Resposta não enviada" : "");
            if (state != CHRONVS_REPLY_WAITING) reply_queued = false;
        }
    }
}

void chronvs_notification_view_open(lv_obj_t *new_host, bool only_unread, int32_t detail_id,
                                    void (*close)(void)) {
    chronvs_notification_view_close();
    host = new_host;
    unread_only = only_unread;
    compose_done = NULL;
    char_limit = REPLY_CHARS;
    close_cb = close;
    id_count = chronvs_phone_notifications_ids(ids, CHRONVS_PHONE_NOTIFICATION_LIMIT, only_unread);
    view = top = LIST;
    if (detail_id >= 0 && chronvs_phone_notifications_get(detail_id, &current)) {
        view = DETAIL;
        if (id_count <= 1) top = DETAIL;
    }
    if (!view_timer) view_timer = lv_timer_create(view_poll, 100, NULL);
    lv_timer_resume(view_timer);
    rebuild();
}

void chronvs_notification_view_close(void) {
    if (page) lv_obj_del(page);
    page = text = keyboard = status = emoji_panel = NULL;
    host = NULL;
    close_cb = NULL;
    if (view_timer) lv_timer_pause(view_timer);
}

void chronvs_notification_view_compose(lv_obj_t *new_host, const char *title, const char *initial,
                                       unsigned limit, const char *(*done)(const char *text),
                                       void (*close)(void)) {
    chronvs_notification_view_close();
    host = new_host;
    unread_only = false;
    close_cb = close;
    compose_done = done;
    char_limit = limit ? limit : REPLY_CHARS;
    snprintf(compose_title, sizeof(compose_title), "%s", title);
    Notas_editor_load(&editor, initial ? initial : "");
    draft_id = -1; /* The notification draft shared this editor. */
    symbols = false;
    id_count = 0;
    view = top = REPLY;
    if (!view_timer) view_timer = lv_timer_create(view_poll, 100, NULL);
    lv_timer_resume(view_timer);
    rebuild();
}

bool chronvs_notification_view_active(void) { return page != NULL; }
bool chronvs_notification_view_hosted_by(lv_obj_t *owner) { return page && host == owner; }

static void view_show_detail(int32_t id) {
    if (!page || view == REPLY || !chronvs_phone_notifications_get(id, &current)) return;
    view = DETAIL;
    rebuild();
}

/* ---- Arrival card and unread list after waking ------------------------ */

static lv_obj_t *card, *overlay;
static int32_t card_id;
static int64_t card_until_us;
static bool card_woke, started, was_off;
static uint32_t seen_arrivals;
static void card_dismiss(void);
static chronvs_ui_app_input_t card_input = {.back = card_dismiss};

static bool blocked(void) {
    chronvs_phone_event_t event;
    return chronvs_c3_phone_call_active() || chronvs_Relogio_alert() != -2 ||
        chronvs_phone_calendar_alert(&event);
}

static void card_close(void) {
    if (card) lv_obj_del_async(card);
    card = NULL;
    card_woke = false;
}

static void card_dismiss(void) {
    ESP_LOGI(TAG, "Card %ld dismissed by swipe", (long)card_id);
    chronvs_phone_notifications_mark_read(card_id);
    card_close();
}

static void overlay_closed(void) {
    if (overlay) lv_obj_del_async(overlay);
    overlay = NULL;
}

static void overlay_open(int32_t detail_id) {
    overlay = lv_obj_create(lv_layer_top());
    chronvs_Relogio_surface(overlay);
    lv_obj_clear_flag(overlay, LV_OBJ_FLAG_EVENT_BUBBLE);
    chronvs_notification_view_open(overlay, true, detail_id, overlay_closed);
}

static void card_pressed(lv_event_t *event) {
    (void)event;
    /* Reading and touching the card keeps it on screen. */
    card_until_us = esp_timer_get_time() + CARD_MS * 1000LL;
}

static void card_clicked(lv_event_t *event) {
    (void)event;
    if (card_input.consumed || chronvs_system_ui_display_is_off()) {
        ESP_LOGI(TAG, "Card tap ignored (%s)", card_input.consumed ? "swipe" : "display off");
        return;
    }
    const int32_t id = card_id;
    ESP_LOGI(TAG, "Card %ld tapped: opening detail", (long)id);
    card_close();
    if (chronvs_notification_view_active()) view_show_detail(id);
    else overlay_open(id);
}

static void card_show(int32_t id) {
    if (!chronvs_phone_notifications_get(id, &scratch)) return;
    if (card) lv_obj_del(card);
    card_id = id;
    card = lv_obj_create(lv_layer_top());
    chronvs_Relogio_surface(card);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(card, card_pressed, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(card, card_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_t *saved = page;
    page = card; /* label() builds on the current page. */
    char header[80];
    when_of(&scratch, header, sizeof(header));
    lv_obj_t *source = label(header, 54, 230, &chronvs_Notas_font);
    lv_obj_set_style_text_color(source, lv_color_hex(CHRONVS_UI_ACCENT), 0);
    label(scratch.title, 86, 270, &chronvs_Notas_font);
    lv_obj_t *body = label(scratch.body, 122, 290, &chronvs_Notas_font);
    lv_obj_set_height(body, CHRONVS_PX(160));
    const unsigned unread = chronvs_phone_notifications_unread();
    char more[40] = "";
    if (unread > 1) snprintf(more, sizeof(more), "+%u não lidas", unread - 1);
    label(more, 296, 220, &chronvs_Notas_font);
    lv_obj_t *hint = label("Toque para abrir", 330, 220, &chronvs_Notas_font);
    lv_obj_set_style_text_color(hint, lv_color_hex(CHRONVS_UI_TEXT_DIM), 0);
    page = saved;
    chronvs_ui_app_input_bind(card, &card_input);
}

void chronvs_c3_notification_ui_poll(void) {
    const int64_t now = esp_timer_get_time();
    int32_t latest;
    const uint32_t arrivals = chronvs_phone_notifications_arrivals(&latest);
    if (!started) {
        started = true;
        seen_arrivals = arrivals;
        was_off = chronvs_system_ui_display_is_off();
    }
    if (arrivals != seen_arrivals) {
        seen_arrivals = arrivals;
        if (!blocked() && !(page && view == REPLY)) {
            const bool off = chronvs_system_ui_display_is_off();
            const bool woke = card ? card_woke : off;
            card_show(latest);
            card_woke = woke;
            chronvs_system_ui_notify_activity();
            card_until_us = now + CARD_MS * 1000LL;
            ESP_LOGI(TAG, "Showing notification %ld (display was %s)", (long)latest, off ? "off" : "on");
        }
    }
    if (card && now >= card_until_us) {
        const bool woke = card_woke;
        ESP_LOGI(TAG, "Card %ld timed out", (long)card_id);
        card_close();
        /* Leave the screen as the notification found it. */
        if (woke) chronvs_system_ui_display_sleep();
    }
    const bool off = chronvs_system_ui_display_is_off();
    if (card && off) card_close();
    if (was_off && !off && !card && !overlay && !chronvs_notification_view_active() && !blocked()) {
        int32_t unread[CHRONVS_PHONE_NOTIFICATION_LIMIT];
        const unsigned count = chronvs_phone_notifications_ids(unread, CHRONVS_PHONE_NOTIFICATION_LIMIT, true);
        if (count) overlay_open(count == 1 ? unread[0] : -1);
    }
    was_off = chronvs_system_ui_display_is_off();
}
