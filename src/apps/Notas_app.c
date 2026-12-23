/* Notas: list of notes and the editor (text on top, multi-tap keyboard
 * below) using the shared Notas editor; saves 1.5 s after the last edit and
 * on leaving, through services/Notas_service.c. See docs/apps.md#notas. */
#include "apps/app_catalog.h"
#include "services/Notas_service.h"
#include "ui/control_style.h"
#include "ui/Notas_font.h"
#include "ui/system_ui.h"
#include "ui/app_input.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui/icon_draw.h"
#include "ui/arc_list.h"

static chronvs_arc_list_t notes_list;
static lv_obj_t *root, *page, *textarea, *status, *keyboard, *dialog;
static lv_timer_t *refresh;
static Notas_editor_t *const editor = &Notas_shared_editor;
static int slot = -1;
static bool dirty, save_error, reading, active, cursor_visible, was_off, symbols;
static uint32_t changed_at, blink_at;
static lv_point_t text_start;
static int start_scroll;
static bool text_dragged;
static unsigned kept_cursor;

static void show_list(void);
static void open_editor(int index);
static void update_editor(bool text_changed);
static void back(void);
static chronvs_ui_app_input_t input_state = {.back = back};
static void update_keys(void);
static void keyboard_event(lv_event_t *event);
static int pressed_key = -1, held_key = -1;
static bool save_note(void);

/* The editor is shared with Lembretes and the reply keyboard, which can open
 * over this screen. Save the note before giving it away and load it again
 * when the user types here. */
static void release_editor(void) { kept_cursor = editor->cursor; save_note(); }
static bool editor_owned(void) { return Notas_editor_owned(release_editor); }
static void own_editor(void) {
    if (Notas_editor_claim(release_editor) || slot < 0) return;
    const Notas_note_t *note = chronvs_Notas_get((unsigned)slot);
    Notas_editor_load(editor, note ? note->text : "");
    Notas_editor_move(editor, kept_cursor);
}

/* Keep composition feedback local: no change to the global LVGL label layout. */
static void draw_pending(lv_event_t *event) {
    if (!editor_owned() || editor->pending_key < 0 || !editor->cursor || reading) return;
    lv_obj_t *text_label = lv_event_get_target(event);
    lv_point_t position;
    lv_label_get_letter_pos(text_label, editor->cursor - 1, &position);
    lv_area_t area; lv_obj_get_coords(text_label, &area);
    size_t offset = Notas_text_offset(editor->text, editor->cursor - 1);
    const unsigned char *text = (const unsigned char *)editor->text + offset;
    uint32_t character = text[0] < 128 ? text[0] : ((text[0] & 31u) << 6) | (text[1] & 63u);
    lv_coord_t width = lv_font_get_glyph_width(&chronvs_Notas_font, character, 0);
    lv_point_t start = {area.x1 + position.x, area.y1 + position.y + lv_font_get_line_height(&chronvs_Notas_font) - 1};
    lv_point_t end = {start.x + (width > 1 ? width - 1 : 1), start.y};
    lv_draw_line_dsc_t line; lv_draw_line_dsc_init(&line);
    line.color = lv_color_hex(CHRONVS_UI_ACCENT); line.width = CHRONVS_PX(2);
    lv_draw_line(lv_event_get_draw_ctx(event), &line, &start, &end);
}

/* LVGL clips scrolled children to the outer object, including its padding.
 * Restrict this label to the text viewport so previous lines cannot show
 * through the top inset of the editor-> */
static void text_draw_event(lv_event_t *event) {
    static lv_area_t clip;
    static const lv_area_t *original;
    lv_event_code_t code = lv_event_get_code(event);
    if (code != LV_EVENT_DRAW_MAIN_BEGIN && code != LV_EVENT_DRAW_MAIN_END) return;
    lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(event);
    if (code == LV_EVENT_DRAW_MAIN_BEGIN) {
        lv_area_t content;
        lv_obj_get_content_coords(textarea, &content);
        original = ctx->clip_area;
        if (!_lv_area_intersect(&clip, original, &content))
            clip = (lv_area_t){0, 0, -1, -1};
        ctx->clip_area = &clip;
    } else {
        draw_pending(event);
        ctx->clip_area = original;
    }
}

static lv_obj_t *label(lv_obj_t *parent, const char *text, int x, int y, int width) {
    lv_obj_t *obj = lv_label_create(parent);
    lv_obj_set_style_text_color(obj, lv_color_hex(CHRONVS_UI_TEXT), 0);
    lv_label_set_text(obj, text);
    if (width) lv_obj_set_width(obj, CHRONVS_PX(width));
    lv_obj_set_pos(obj, CHRONVS_PX(x), CHRONVS_PX(y));
    return obj;
}
static lv_obj_t *button(lv_obj_t *parent, const char *text, int x, int y, int w, int h,
                        lv_event_cb_t cb, intptr_t value, bool outline) {
    lv_obj_t *obj = lv_btn_create(parent);
    chronvs_ui_style_control(obj, outline);
    lv_obj_set_size(obj, CHRONVS_PX(w), CHRONVS_PX(h)); lv_obj_set_pos(obj, CHRONVS_PX(x), CHRONVS_PX(y));
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLL_ON_FOCUS);
    lv_obj_add_event_cb(obj, cb, LV_EVENT_ALL, (void *)value);
    lv_obj_t *caption = lv_label_create(obj);
    lv_label_set_text(caption, text); lv_obj_center(caption);
    return obj;
}
static void new_page(void) {
    if (page) lv_obj_del(page);
    textarea = status = keyboard = dialog = NULL;
    page = lv_obj_create(root); lv_obj_remove_style_all(page);
    lv_obj_set_size(page, CHRONVS_SCREEN_SIZE, CHRONVS_SCREEN_SIZE);
    lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);
}
static bool save_note(void) {
    if (!editor_owned()) return !save_error;
    Notas_editor_confirm(editor);
    if (!dirty || slot < 0) return true;
    save_error = !chronvs_Notas_save((unsigned)slot, editor->text);
    if (!save_error) dirty = false;
    return !save_error;
}
static void back(void) {
    if (dialog) { lv_obj_del(dialog); dialog = NULL; return; }
    if (slot < 0) { chronvs_app_open("apps"); return; }
    if (!save_note()) { update_editor(false); return; }
    slot = -1; show_list();
}
static void row_event(lv_event_t *event) {
    int index = (int)(intptr_t)lv_event_get_user_data(event);
    if (index < 0) index = chronvs_Notas_free_slot();
    if (index >= 0) open_editor(index);
}
/* Copies line number line (0 or 1) of text, up to 36 characters. */
static void note_line(const char *text, unsigned line, char *out, size_t size) {
    for (; line && text; --line) { text = strchr(text, '\n'); if (text) ++text; }
    out[0] = 0;
    if (!text) return;
    size_t n = Notas_text_offset(text, 36);
    if (n >= size) n = size - 1;
    memcpy(out, text, n); out[n] = 0;
    char *newline = strchr(out, '\n'); if (newline) *newline = 0;
}
/* Launcher-style list, newest first; "Nova nota" is the last row. */
static void show_list(void) {
    new_page();
    bool ready = chronvs_Notas_init();
    chronvs_arc_list_create(&notes_list, page);
    unsigned order[Notas_NOTE_LIMIT], count = 0;
    for (unsigned i = 0; i < Notas_NOTE_LIMIT; ++i) {
        const Notas_note_t *note = chronvs_Notas_get(i); if (!note) continue;
        unsigned j = count++;
        while (j && chronvs_Notas_get(order[j-1])->revision < note->revision) {
            order[j] = order[j-1]; --j;
        }
        order[j] = i;
    }
    for (unsigned i = 0; i < count; ++i) {
        const char *text = chronvs_Notas_get(order[i])->text;
        char title[90], detail[90];
        note_line(text, 0, title, sizeof(title));
        note_line(text, 1, detail, sizeof(detail));
        chronvs_arc_list_add(&notes_list, LV_SYMBOL_FILE, *title ? title : "Nota", detail, false,
                             row_event, order[i]);
    }
    char detail[32];
    if (!ready) snprintf(detail, sizeof(detail), "Falha ao abrir notas");
    else if (count == Notas_NOTE_LIMIT) snprintf(detail, sizeof(detail), "Limite de %u notas", Notas_NOTE_LIMIT);
    else snprintf(detail, sizeof(detail), "%u de %u", count, Notas_NOTE_LIMIT);
    lv_obj_t *create = chronvs_arc_list_add(&notes_list, LV_SYMBOL_PLUS, "Nova nota", detail, true, row_event, -1);
    if (!ready || count == Notas_NOTE_LIMIT) lv_obj_add_state(create, LV_STATE_DISABLED);
    chronvs_arc_list_finish(&notes_list);
    chronvs_ui_app_input_bind(page, &input_state);
}
static void update_editor(bool text_changed) {
    if (!textarea || chronvs_system_ui_display_is_off()) return;
    bool follow_cursor = text_changed || lv_textarea_get_cursor_pos(textarea) != editor->cursor;
    if (text_changed) lv_textarea_set_text(textarea, editor->text);
    lv_textarea_set_cursor_pos(textarea, editor->cursor);
    if (follow_cursor) {
        lv_obj_update_layout(textarea);
        lv_point_t position;
        lv_label_get_letter_pos(lv_textarea_get_label(textarea), editor->cursor, &position);
        int scroll = lv_obj_get_scroll_y(textarea);
        int height = lv_obj_get_content_height(textarea);
        const int line_height = lv_font_get_line_height(&chronvs_Notas_font);
        const int line_step = line_height + CHRONVS_PX(1);
        if (position.y < scroll) scroll = position.y;
        else if (position.y + line_height > scroll + height)
            scroll = ((position.y + line_height - height + line_step - 1) / line_step) * line_step;
        lv_obj_scroll_to_y(textarea, scroll, LV_ANIM_OFF);
    }
    char message[64];
    snprintf(message, sizeof(message), "%s  %u/%u", save_error ? "Falha ao salvar" :
             dirty ? "Salvando" : "Salvo", Notas_text_length(editor->text), Notas_MAX_CHARS);
    lv_label_set_text(status, message);
    update_keys();
    lv_obj_invalidate(lv_textarea_get_label(textarea));
    cursor_visible = true; blink_at = lv_tick_get();
    lv_obj_set_style_opa(textarea, reading ? LV_OPA_TRANSP : LV_OPA_COVER, LV_PART_CURSOR);
}
static void changed(void) {
    dirty = true; save_error = false; changed_at = lv_tick_get(); update_editor(true);
}
static void press_key(unsigned key) {
    own_editor();
    if (symbols && key < Notas_LETTER_KEYS) key += Notas_SYMBOL_FIRST;
    if (Notas_editor_key(editor, key, lv_tick_get())) changed();
}
static void text_event(lv_event_t *event) {
    lv_indev_t *input = lv_indev_get_act(); if (!input) return;
    lv_point_t point; lv_indev_get_point(input, &point);
    lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSED) {
        own_editor();
        Notas_editor_confirm(editor); text_start = point;
        start_scroll = lv_obj_get_scroll_y(textarea); text_dragged = false;
        update_editor(false);
        lv_obj_scroll_to_y(textarea, start_scroll, LV_ANIM_OFF);
    } else if (code == LV_EVENT_PRESSING) {
        if (abs(point.x-text_start.x) > CHRONVS_PX(10) || abs(point.y-text_start.y) > CHRONVS_PX(10)) text_dragged = true;
    } else if (code == LV_EVENT_RELEASED) {
        if (!text_dragged && !reading) {
            lv_obj_t *text_label = lv_textarea_get_label(textarea);
            lv_area_t coords; lv_obj_get_coords(text_label, &coords);
            lv_point_t relative = {point.x-coords.x1, point.y-coords.y1};
            Notas_editor_move(editor, lv_label_get_letter_on(text_label, &relative)); update_editor(false);
        }
    }
}
static void toolbar_action(int action) {
    own_editor();
    if (action == 0) { if (Notas_editor_backspace(editor)) changed(); }
    else if (action == 1) { if (Notas_editor_insert(editor, "\n")) changed(); }
    else if (action == 2) {
        Notas_editor_confirm(editor); reading = !reading;
        if (reading) lv_obj_add_flag(keyboard, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_clear_flag(keyboard, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_height(textarea, CHRONVS_PX(reading ? 218 : 112));
        update_editor(true);
    } else if (action == 3) {
        Notas_editor_shift(editor); update_editor(false);
    } else if (action == 4) {
        if (Notas_editor_insert(editor, " ")) changed();
    } else if (action == 5) {
        Notas_editor_confirm(editor); symbols = !symbols; update_editor(false);
    }
}
static void toolbar_event(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_SHORT_CLICKED) return;
    toolbar_action((int)(intptr_t)lv_event_get_user_data(event));
}

/* The keyboard is one object that draws its 20 keys and finds the one under
 * the finger: 20 styled buttons with 33 labels cost about 10 KB of the 48 KB
 * LVGL heap (23/12/2026), as the reply keyboard's emoji grid showed before.
 * Keys keep the shared control look (filled or outlined circles, accent
 * when checked). Positions in the 412 px reference, from the keyboard's corner. */
enum { KEY_COUNT = 20, KEY_SIZE = 44, KEY_SLOP = 10 };
typedef struct { int16_t x, y; int8_t letter, action; bool outline; } notas_key_t;
static const notas_key_t keys[KEY_COUNT] = {
    {0, 0, 0, -1, false}, {52, 0, 1, -1, false}, {104, 0, 2, -1, false}, {156, 0, 3, -1, false},
    {208, 0, 4, -1, false}, {260, 0, 5, -1, false}, {0, 48, 6, -1, false}, {52, 48, 7, -1, false},
    {104, 48, 8, -1, false}, {156, 48, 9, -1, false}, {208, 48, 10, -1, false}, {260, 48, 11, -1, false},
    {26, 96, 12, -1, false}, {78, 96, -1, 3, true}, {130, 96, 13, -1, false}, {182, 96, 14, -1, false},
    {234, 96, -1, 0, true}, {78, 144, -1, 4, true}, {130, 144, -1, 1, true}, {182, 144, -1, 5, true},
};
static lv_point_t key_start;

static int key_at(const lv_point_t *point) {
    lv_area_t area; lv_obj_get_coords(keyboard, &area);
    for (int i = 0; i < KEY_COUNT; ++i) {
        const lv_coord_t x = area.x1 + CHRONVS_PX(keys[i].x), y = area.y1 + CHRONVS_PX(keys[i].y);
        if (point->x >= x && point->x < x + CHRONVS_PX(KEY_SIZE) && point->y >= y && point->y < y + CHRONVS_PX(KEY_SIZE))
            return i;
    }
    return -1;
}

static void key_label(lv_draw_ctx_t *ctx, const lv_area_t *box, const char *text, const lv_font_t *font,
                      lv_color_t color, lv_coord_t dy, bool top) {
    lv_draw_label_dsc_t label;
    lv_draw_label_dsc_init(&label);
    label.font = font;
    label.color = color;
    label.align = LV_TEXT_ALIGN_CENTER;
    const lv_coord_t height = lv_font_get_line_height(font);
    lv_area_t area = {box->x1, 0, box->x2, 0};
    area.y1 = top ? box->y1 + dy : (box->y1 + box->y2 + 1 - height) / 2 + dy;
    area.y2 = area.y1 + height;
    lv_draw_label(ctx, &label, &area, text, NULL);
}

static void draw_keyboard(lv_event_t *event) {
    static const char *letters[13] = {"ab", "cd", "ef", "gh", "ij", "kl", "mn", "op", "qr", "st", "uv", "wx", "yz"};
    static const char *upper[13] = {"AB", "CD", "EF", "GH", "IJ", "KL", "MN", "OP", "QR", "ST", "UV", "WX", "YZ"};
    static const char *marks[13] = {".,", "?!", ":;", "\"'", "()", "[]", "{}", "<>", "+-=", "*/\\", "_@", "#$%", "&|~^`"};
    static const char *const toolbar[6] = {LV_SYMBOL_BACKSPACE, LV_SYMBOL_NEW_LINE, "", LV_SYMBOL_UP, "_", ""};
    lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(event);
    lv_area_t area; lv_obj_get_coords(keyboard, &area);
    const bool shifted = editor->shift || (editor->pending_key >= 0 && editor->pending_shift);
    for (int i = 0; i < KEY_COUNT; ++i) {
        const notas_key_t *k = &keys[i];
        lv_area_t box = {area.x1 + CHRONVS_PX(k->x), area.y1 + CHRONVS_PX(k->y), 0, 0};
        box.x2 = box.x1 + CHRONVS_PX(KEY_SIZE) - 1;
        box.y2 = box.y1 + CHRONVS_PX(KEY_SIZE) - 1;
        lv_area_t visible;
        if (!_lv_area_intersect(&visible, &box, ctx->clip_area)) continue;
        const bool checked = k->action == 3 && shifted, pressed = i == pressed_key;
        lv_draw_rect_dsc_t rect;
        lv_draw_rect_dsc_init(&rect);
        rect.radius = LV_RADIUS_CIRCLE;
        rect.bg_color = lv_color_hex(checked ? (pressed ? 0xD9A442 : CHRONVS_UI_ACCENT)
                                     : pressed ? CHRONVS_UI_SURFACE_PRESSED
                                     : k->outline ? CHRONVS_UI_PANEL : CHRONVS_UI_SURFACE);
        rect.border_width = k->outline ? 1 : 0;
        rect.border_color = lv_color_hex(checked ? CHRONVS_UI_ACCENT : CHRONVS_UI_OUTLINE);
        lv_draw_rect(ctx, &rect, &box);
        const lv_color_t ink = lv_color_hex(checked ? CHRONVS_UI_PANEL : CHRONVS_UI_TEXT);
        if (k->letter >= 0 && k->letter < Notas_LETTER_KEYS) {
            const int n = k->letter;
            const bool digits = !symbols && n >= 3; /* Multi-tap keys carry their number below. */
            key_label(ctx, &box, symbols ? marks[n] : shifted ? upper[n] : letters[n],
                      symbols ? CHRONVS_FONT_12 : CHRONVS_FONT_18, ink, digits ? CHRONVS_PX(3) : 0, digits);
            if (digits) {
                const char number[2] = {n == 12 ? '0' : (char)('1' + n - 3), 0};
                const lv_coord_t h = lv_font_get_line_height(CHRONVS_FONT_12);
                key_label(ctx, &box, number, CHRONVS_FONT_12, ink, CHRONVS_PX(KEY_SIZE) - h - CHRONVS_PX(3), true);
            }
        } else if (k->letter >= 0) {
            key_label(ctx, &box, k->letter == 13 ? ".,?!" : "@#&", CHRONVS_FONT_14, ink, 0, false);
        } else if (k->action == 5) {
            key_label(ctx, &box, symbols ? "abc" : "#+=", CHRONVS_FONT_14, ink, 0, false);
        } else {
            key_label(ctx, &box, toolbar[k->action], CHRONVS_UI_CONTROL_FONT, ink, 0, false);
        }
    }
}

static void act(int index) {
    if (index < 0) return;
    if (keys[index].letter >= 0) press_key((unsigned)keys[index].letter);
    else toolbar_action(keys[index].action);
}

static void keyboard_event(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_DRAW_MAIN) { draw_keyboard(event); return; }
    lv_indev_t *input = lv_indev_get_act();
    lv_point_t point = {0, 0};
    if (input) lv_indev_get_point(input, &point);
    if (code == LV_EVENT_PRESSED) {
        held_key = pressed_key = key_at(&point);
        key_start = point;
        lv_obj_invalidate(keyboard);
    } else if (code == LV_EVENT_PRESSING && held_key >= 0) {
        /* A drag (the back gesture, a scroll) is no key press. */
        if (abs(point.x - key_start.x) > CHRONVS_PX(KEY_SLOP) || abs(point.y - key_start.y) > CHRONVS_PX(KEY_SLOP)) {
            held_key = pressed_key = -1;
            lv_obj_invalidate(keyboard);
        }
    } else if (code == LV_EVENT_LONG_PRESSED_REPEAT) {
        if (held_key >= 0 && keys[held_key].action == 0) toolbar_action(0); /* Backspace repeats. */
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        pressed_key = -1;
        lv_obj_invalidate(keyboard);
        if (code == LV_EVENT_PRESS_LOST) held_key = -1;
    } else if (code == LV_EVENT_SHORT_CLICKED) {
        const int index = held_key;
        held_key = -1;
        act(index);
    }
}
static void delete_event(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_SHORT_CLICKED) return;
    int action = (int)(intptr_t)lv_event_get_user_data(event);
    if (action == 1) {
        if (!chronvs_Notas_save((unsigned)slot, "")) {
            lv_obj_t *message = lv_obj_get_child(dialog, 0);
            lv_label_set_text(message, "Falha ao excluir"); return;
        }
        dirty = false; slot = -1; show_list(); return;
    }
    if (action == 2) { lv_obj_del(dialog); dialog = NULL; return; }
    own_editor();
    Notas_editor_confirm(editor);
    dialog = lv_obj_create(page); lv_obj_remove_style_all(dialog); lv_obj_set_size(dialog, CHRONVS_SCREEN_SIZE, CHRONVS_SCREEN_SIZE);
    lv_obj_set_style_bg_color(dialog, lv_color_hex(CHRONVS_UI_PANEL), 0);
    lv_obj_set_style_bg_opa(dialog, LV_OPA_COVER, 0);
    lv_obj_t *message = label(dialog, "Excluir esta nota?", 76, 148, 260);
    lv_obj_set_style_text_align(message, LV_TEXT_ALIGN_CENTER, 0);
    button(dialog, "Cancelar", 80, 228, 120, 54, delete_event, 2, true);
    button(dialog, "Excluir", 212, 228, 120, 54, delete_event, 1, false);
    chronvs_ui_app_input_bind(dialog, &input_state);
}
static void open_editor(int index) {
    slot = index; const Notas_note_t *note = chronvs_Notas_get((unsigned)index);
    Notas_editor_claim(release_editor);
    Notas_editor_load(editor, note ? note->text : "");
    dirty = save_error = reading = symbols = false;
    new_page();
    button(page, LV_SYMBOL_TRASH, 286, 42, 36, 36, delete_event, 0, true);
    button(page, LV_SYMBOL_KEYBOARD, 90, 42, 36, 36, toolbar_event, 2, true);
    status = label(page, "", 110, 66, 192);
    lv_obj_set_style_text_font(status, CHRONVS_FONT_12, 0);
    lv_obj_set_style_text_align(status, LV_TEXT_ALIGN_CENTER, 0);
    textarea = lv_textarea_create(page); lv_obj_remove_style_all(textarea);
    lv_obj_set_pos(textarea, CHRONVS_PX(66), CHRONVS_PX(82)); lv_obj_set_size(textarea, CHRONVS_PX(280), CHRONVS_PX(112));
    lv_obj_set_style_pad_all(textarea, CHRONVS_PX(6), 0);
    lv_obj_set_style_text_font(textarea, &chronvs_Notas_font, 0);
    lv_obj_set_style_text_color(textarea, lv_color_hex(CHRONVS_UI_TEXT), 0);
    lv_obj_set_style_text_line_space(textarea, 1, 0);
    lv_obj_set_style_border_width(textarea, CHRONVS_PX(1), 0);
    lv_obj_set_style_border_color(textarea, lv_color_hex(CHRONVS_UI_SURFACE), 0);
    lv_obj_set_style_radius(textarea, CHRONVS_PX(10), 0);
    lv_obj_set_style_border_width(textarea, CHRONVS_PX(2), LV_PART_CURSOR);
    lv_obj_set_style_border_side(textarea, LV_BORDER_SIDE_LEFT, LV_PART_CURSOR);
    lv_obj_set_style_border_color(textarea, lv_color_hex(CHRONVS_UI_ACCENT), LV_PART_CURSOR);
    lv_obj_set_style_anim_time(textarea, 0, LV_PART_CURSOR);
    lv_obj_t *text_label = lv_textarea_get_label(textarea);
    lv_obj_add_event_cb(text_label, text_draw_event, LV_EVENT_ALL, NULL);
    lv_textarea_set_cursor_click_pos(textarea, false);
    lv_obj_set_scroll_dir(textarea, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(textarea, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_clear_flag(textarea, LV_OBJ_FLAG_SCROLL_ELASTIC | LV_OBJ_FLAG_SCROLL_MOMENTUM);
    lv_obj_add_event_cb(textarea, text_event, LV_EVENT_ALL, NULL);
    keyboard = lv_obj_create(page); lv_obj_remove_style_all(keyboard);
    lv_obj_set_pos(keyboard, CHRONVS_PX(54), CHRONVS_PX(204)); lv_obj_set_size(keyboard, CHRONVS_PX(304), CHRONVS_PX(188));
    lv_obj_clear_flag(keyboard, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(keyboard, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(keyboard, keyboard_event, LV_EVENT_ALL, NULL);
    pressed_key = -1;
    update_editor(true);
    chronvs_ui_app_input_bind(page, &input_state);
}
static void update_keys(void) {
    if (keyboard) lv_obj_invalidate(keyboard);
}
static void poll(lv_timer_t *timer) {
    (void)timer;
    if (!active || slot < 0 || !editor_owned()) return;
    uint32_t now = lv_tick_get();
    bool expired = Notas_editor_expire(editor, now);
    bool saved = false;
    if (dirty && (uint32_t)(now-changed_at) >= (save_error ? 10000u : 1500u)) {
        save_note(); changed_at = now; saved = true;
    }
    if (chronvs_system_ui_display_is_off()) { was_off = true; return; }
    if (expired || saved || was_off) { update_editor(false); was_off = false; }
    if (!reading && !dialog && (uint32_t)(now-blink_at) >= 500) {
        cursor_visible = !cursor_visible; blink_at = now;
        lv_obj_set_style_opa(textarea, cursor_visible ? LV_OPA_COVER : LV_OPA_TRANSP, LV_PART_CURSOR);
    }
}
/* Page with three lines of text. */
static void draw_icon(const chronvs_icon_t *icon) {
    chronvs_icon_frame(icon, 9, 4, 35, 40, 4, CHRONVS_UI_ACCENT);
    chronvs_icon_line(icon, 15, 14, 29, 14, CHRONVS_UI_ACCENT);
    chronvs_icon_line(icon, 15, 22, 29, 22, CHRONVS_UI_ACCENT);
    chronvs_icon_line(icon, 15, 30, 22, 30, CHRONVS_UI_TEXT);
}

static void create_icon(lv_obj_t *parent) { chronvs_icon_bind(parent, draw_icon); }
static lv_obj_t *create(lv_obj_t *parent) {
    root = lv_obj_create(parent); lv_obj_remove_style_all(root); lv_obj_set_size(root, CHRONVS_SCREEN_SIZE, CHRONVS_SCREEN_SIZE);
    lv_obj_set_style_bg_color(root, lv_color_hex(CHRONVS_UI_PANEL), 0);
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
    lv_obj_clear_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    show_list(); refresh = lv_timer_create(poll, 50, NULL); lv_timer_pause(refresh);
    return root;
}
static void show(void) {
    active = true; lv_timer_resume(refresh);
    if (slot >= 0) { own_editor(); update_editor(true); } else show_list();
}
static void hide(void) {
    save_note(); active = false; lv_timer_pause(refresh);
}
const chronvs_app_t chronvs_Notas_app = {
    .id = "Notas", .name = "Notas", .create_icon = create_icon, .launcher_visible = true,
    .create = create, .on_show = show, .on_hide = hide,
};
CHRONVS_REGISTER_APP(chronvs_Notas_app)
