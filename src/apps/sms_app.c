/* SMS: up to 10 contacts created on the watch (name and number) and new
 * messages sent through Gadgetbridge (compact C3). The name and the message
 * use the notification reply keyboard; the number has its own keypad.
 *
 * Gestures: tap a contact to write, tap "Novo contato" to create, swipe a
 * contact from right to left to delete it, swipe right to go back (number ->
 * name -> list -> launcher). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "apps/app_catalog.h"
#include "c3/phone_notification_ui.h"
#include "c3/phone_time.h"
#include "core/Notas_text.h"
#include "esp_log.h"
#include "services/phone_contacts.h"
#include "ui/Notas_font.h"
#include "ui/Relogio_widgets.h"
#include "ui/app_input.h"
#include "ui/arc_list.h"

static const char *TAG = "chronvs_sms";
enum { NAME_CHARS = 20, MESSAGE_CHARS = 120, NEW_ROW = -1 };

typedef enum { LIST, NAME, PHONE, MESSAGE } step_t;
static lv_obj_t *root, *page, *status, *number;
static lv_timer_t *timer;
static step_t step;
static chronvs_arc_list_t arc;
static chronvs_phone_contact_t contact; /* Draft or message target. */
static char notice[48];
static bool step_done, sending;
static chronvs_reply_state_t shown_state;
static void back(void);
static void show_step(step_t next);
static chronvs_ui_app_input_t input = {.back = back};
static chronvs_ui_app_input_t list_input = {.back = back};

static bool touch_consumed(void) { return input.consumed || list_input.consumed; }

static lv_obj_t *label(const char *text, int y, int width, const lv_font_t *font) {
    lv_obj_t *obj = chronvs_Relogio_label(page, text, y, font);
    lv_obj_set_size(obj, CHRONVS_PX(width), lv_font_get_line_height(font));
    lv_obj_set_style_text_align(obj, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(obj, LV_LABEL_LONG_DOT);
    return obj;
}

/* First character of the name, upper-cased when it is an ASCII letter. */
static void badge_of(const char *name, char *badge, size_t size) {
    const unsigned char first = (unsigned char)name[0];
    const size_t length = first < 0x80 ? 1 : first >= 0xf0 ? 4 : first >= 0xe0 ? 3 : 2;
    if (!first || length >= size || strlen(name) < length) { snprintf(badge, size, "?"); return; }
    memcpy(badge, name, length);
    badge[length] = '\0';
    if (length == 1 && badge[0] >= 'a' && badge[0] <= 'z') badge[0] -= 'a' - 'A';
}

/* ---- Contact list ------------------------------------------------------ */

static lv_point_t delete_start;
static int delete_index;

static void delete_now(void *unused) {
    (void)unused;
    if (step != LIST || !page) return;
    snprintf(notice, sizeof(notice), "%s",
             chronvs_phone_contacts_delete((unsigned)delete_index) ? "Contato excluído" : "Não foi possível excluir");
    show_step(LIST);
}

static void delete_event(lv_event_t *event) {
    lv_indev_t *indev = lv_indev_get_act();
    if (!indev) return;
    lv_point_t p;
    lv_indev_get_point(indev, &p);
    if (lv_event_get_code(event) == LV_EVENT_PRESSED) { delete_start = p; return; }
    if (touch_consumed()) return;
    const int dx = delete_start.x - p.x, dy = abs(p.y - delete_start.y);
    if (dx > CHRONVS_PX(80) && dx > dy + CHRONVS_PX(20)) {
        /* Mirror of the back gesture; consume the contact so no tap follows. */
        list_input.consumed = input.consumed = true;
        lv_indev_wait_release(indev);
        delete_index = (int)(intptr_t)lv_event_get_user_data(event);
        lv_async_call(delete_now, NULL); /* The row is deleted with its page. */
    }
}

static void row_clicked(lv_event_t *event) {
    if (touch_consumed()) return;
    const int index = (int)(intptr_t)lv_event_get_user_data(event);
    notice[0] = '\0';
    if (index == NEW_ROW) {
        memset(&contact, 0, sizeof(contact));
        show_step(NAME);
    } else if (chronvs_phone_contacts_get((unsigned)index, &contact)) {
        show_step(MESSAGE);
    }
}

static void list_page(void) {
    lv_obj_t *list = chronvs_arc_list_create(&arc, page);
    const unsigned count = chronvs_phone_contacts_count();
    for (unsigned i = 0; i < count; ++i) {
        chronvs_phone_contact_t item;
        if (!chronvs_phone_contacts_get(i, &item)) continue;
        char badge[8];
        badge_of(item.name, badge, sizeof(badge));
        lv_obj_t *row = chronvs_arc_list_add(&arc, badge, item.name, item.phone, false, row_clicked, (intptr_t)i);
        if (row) {
            lv_obj_add_event_cb(row, delete_event, LV_EVENT_PRESSED, (void *)(intptr_t)i);
            lv_obj_add_event_cb(row, delete_event, LV_EVENT_PRESSING, (void *)(intptr_t)i);
        }
    }
    if (count < CHRONVS_PHONE_CONTACT_LIMIT) {
        char detail[24];
        snprintf(detail, sizeof(detail), "%u de %u", count, CHRONVS_PHONE_CONTACT_LIMIT);
        chronvs_arc_list_add(&arc, LV_SYMBOL_PLUS, "Novo contato", detail, true, row_clicked, NEW_ROW);
    }
    chronvs_arc_list_finish(&arc);
    chronvs_ui_app_input_bind(list, &list_input);
    status = label(notice, 372, 220, &chronvs_Notas_font);
    lv_obj_set_style_text_color(status, lv_color_hex(CHRONVS_UI_TEXT_DIM), 0);
    shown_state = CHRONVS_REPLY_IDLE;
}

/* ---- Name and message: the shared keyboard ----------------------------- */

static const char *name_done(const char *text) {
    if (strlen(text) >= sizeof(contact.name)) return "Nome longo demais";
    snprintf(contact.name, sizeof(contact.name), "%s", text);
    step_done = true;
    return NULL;
}

static const char *message_done(const char *text) {
    if (!chronvs_c3_phone_sms(contact.phone, text)) return "Aguarde o envio anterior";
    ESP_LOGI(TAG, "SMS queued (%u characters)", Notas_text_length(text));
    sending = true;
    snprintf(notice, sizeof(notice), "SMS na fila...");
    step_done = true;
    return NULL;
}

/* The editor closed: after OK (step_done) or a right swipe. */
static void composer_closed(void) {
    if (!root) return;
    show_step(step == NAME && step_done ? PHONE : LIST);
}

/* ---- Number keypad ----------------------------------------------------- */

static const char *const keypad_map[] = {"1", "2", "3", LV_SYMBOL_BACKSPACE, "\n",
                                         "4", "5", "6", "+", "\n",
                                         "7", "8", "9", "0", ""};

static void update_number(void) {
    lv_label_set_text(number, contact.phone[0] ? contact.phone : "—");
}

static void keypad_event(lv_event_t *event) {
    if (touch_consumed()) return;
    lv_obj_t *pad = lv_event_get_target(event);
    const uint16_t pressed = lv_btnmatrix_get_selected_btn(pad);
    if (pressed == LV_BTNMATRIX_BTN_NONE) return;
    const char *key = lv_btnmatrix_get_btn_text(pad, pressed);
    const size_t length = strlen(contact.phone);
    if (!strcmp(key, LV_SYMBOL_BACKSPACE)) {
        if (length) contact.phone[length - 1] = '\0';
    } else if (!strcmp(key, "+")) {
        if (!length) strcpy(contact.phone, "+");
    } else if (length + 1 < sizeof(contact.phone)) {
        contact.phone[length] = key[0];
        contact.phone[length + 1] = '\0';
    }
    lv_label_set_text(status, "");
    update_number();
}

static void save_clicked(lv_event_t *event) {
    (void)event;
    if (touch_consumed()) return;
    unsigned digits = 0;
    for (const char *p = contact.phone; *p; ++p) digits += *p >= '0' && *p <= '9';
    if (digits < 3) { lv_label_set_text(status, "Digite o número"); return; }
    if (!chronvs_phone_contacts_add(contact.name, contact.phone)) {
        lv_label_set_text(status, "Não foi possível salvar");
        return;
    }
    snprintf(notice, sizeof(notice), "Contato salvo");
    show_step(LIST);
}

static void phone_page(void) {
    char title[96];
    snprintf(title, sizeof(title), "Telefone de %s", contact.name);
    label(title, 44, 230, &chronvs_Notas_font);
    number = label("", 80, 260, CHRONVS_FONT_24);
    lv_obj_set_style_text_color(number, lv_color_hex(CHRONVS_UI_ACCENT), 0);
    /* One button matrix instead of 12 buttons keeps the LVGL heap low. */
    lv_obj_t *pad = lv_btnmatrix_create(page);
    lv_btnmatrix_set_map(pad, keypad_map);
    lv_obj_set_size(pad, CHRONVS_PX(264), CHRONVS_PX(174));
    lv_obj_align(pad, LV_ALIGN_TOP_MID, 0, CHRONVS_PX(120));
    lv_obj_set_style_bg_opa(pad, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(pad, 0, 0);
    lv_obj_set_style_pad_all(pad, 0, 0);
    lv_obj_set_style_pad_gap(pad, CHRONVS_PX(8), 0);
    lv_obj_set_style_radius(pad, LV_RADIUS_CIRCLE, LV_PART_ITEMS);
    lv_obj_set_style_bg_color(pad, lv_color_hex(CHRONVS_UI_PANEL), LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(pad, LV_OPA_COVER, LV_PART_ITEMS);
    lv_obj_set_style_bg_color(pad, lv_color_hex(CHRONVS_UI_SURFACE), LV_PART_ITEMS | LV_STATE_PRESSED);
    lv_obj_set_style_border_width(pad, CHRONVS_PX(2), LV_PART_ITEMS);
    lv_obj_set_style_border_color(pad, lv_color_hex(CHRONVS_UI_OUTLINE), LV_PART_ITEMS);
    lv_obj_set_style_shadow_width(pad, 0, LV_PART_ITEMS);
    lv_obj_set_style_text_font(pad, CHRONVS_UI_CONTROL_FONT, LV_PART_ITEMS);
    lv_obj_set_style_text_color(pad, lv_color_hex(CHRONVS_UI_TEXT), LV_PART_ITEMS);
    lv_obj_add_event_cb(pad, keypad_event, LV_EVENT_VALUE_CHANGED, NULL);
    chronvs_ui_app_input_bind(pad, &input);
    chronvs_ui_app_input_bind(chronvs_Relogio_action(page, "Salvar", 0, 304, CHRONVS_UI_ACTION_WIDTH, false,
                                                     save_clicked, 0), &input);
    status = label("", 366, 220, &chronvs_Notas_font);
    update_number();
}

/* ---- Steps ------------------------------------------------------------- */

static void show_step(step_t next) {
    step = next;
    step_done = false;
    input.consumed = list_input.consumed = false;
    if (page) lv_obj_del(page);
    page = status = number = NULL;
    if (next == NAME) {
        chronvs_notification_view_compose(root, "Nome do contato", contact.name, NAME_CHARS, name_done,
                                          composer_closed);
        return;
    }
    if (next == MESSAGE) {
        char title[96];
        snprintf(title, sizeof(title), "SMS para %s", contact.name);
        chronvs_notification_view_compose(root, title, "", MESSAGE_CHARS, message_done, composer_closed);
        return;
    }
    page = lv_obj_create(root);
    chronvs_Relogio_surface(page);
    lv_obj_add_flag(page, LV_OBJ_FLAG_CLICKABLE);
    /* Bound while empty; each page binds its clickable subtrees once. */
    chronvs_ui_app_input_bind(page, &input);
    if (next == LIST) list_page();
    else phone_page();
}

static void back(void) {
    if (step == PHONE) show_step(NAME); /* Back to the name, kept as typed. */
    else chronvs_app_open("apps");
}

static void poll(lv_timer_t *unused) {
    (void)unused;
    if (step != LIST || !sending || !status) return;
    const chronvs_reply_state_t state = chronvs_c3_phone_reply_state();
    if (state == shown_state) return;
    shown_state = state;
    const char *text = state == CHRONVS_REPLY_WAITING ? "SMS na fila..." :
        state == CHRONVS_REPLY_SENT ? "SMS enviado ao celular" :
        state == CHRONVS_REPLY_EXPIRED ? "SMS não enviado" : "";
    snprintf(notice, sizeof(notice), "%s", text);
    lv_label_set_text(status, text);
    if (state != CHRONVS_REPLY_WAITING) sending = false;
}

static void show(void) {
    notice[0] = '\0';
    show_step(LIST);
    lv_timer_resume(timer);
}

static void hide(void) {
    lv_timer_pause(timer);
    if (chronvs_notification_view_hosted_by(root)) chronvs_notification_view_close();
    if (page) lv_obj_del(page);
    page = status = number = NULL;
}

static lv_obj_t *create(lv_obj_t *parent) {
    root = lv_obj_create(parent);
    chronvs_Relogio_surface(root);
    timer = lv_timer_create(poll, 200, NULL);
    lv_timer_pause(timer);
    return root;
}

/* Speech bubble with "SMS", distinct from the bell of Notificações. */
static void create_icon(lv_obj_t *parent) {
    lv_obj_t *bubble = lv_obj_create(parent);
    lv_obj_remove_style_all(bubble);
    lv_obj_set_size(bubble, CHRONVS_PX(34), CHRONVS_PX(24));
    lv_obj_align(bubble, LV_ALIGN_CENTER, 0, -CHRONVS_PX(3));
    lv_obj_set_style_radius(bubble, CHRONVS_PX(8), 0);
    lv_obj_set_style_border_width(bubble, CHRONVS_PX(2), 0);
    lv_obj_set_style_border_color(bubble, lv_color_hex(CHRONVS_UI_ACCENT), 0);
    lv_obj_t *tail = lv_obj_create(parent);
    lv_obj_remove_style_all(tail);
    lv_obj_set_size(tail, CHRONVS_PX(8), CHRONVS_PX(8));
    lv_obj_align_to(tail, bubble, LV_ALIGN_OUT_BOTTOM_LEFT, CHRONVS_PX(6), -CHRONVS_PX(5));
    lv_obj_set_style_bg_color(tail, lv_color_hex(CHRONVS_UI_ACCENT), 0);
    lv_obj_set_style_bg_opa(tail, LV_OPA_COVER, 0);
    lv_obj_set_style_transform_angle(tail, 450, 0);
    lv_obj_t *text = lv_label_create(bubble);
    lv_label_set_text(text, "SMS");
    lv_obj_set_style_text_font(text, CHRONVS_FONT_12, 0);
    lv_obj_set_style_text_color(text, lv_color_hex(CHRONVS_UI_ACCENT), 0);
    lv_obj_center(text);
}

static const chronvs_app_t app = {
    .id = "sms", .name = "SMS", .launcher_visible = true,
    .create_icon = create_icon, .create = create, .on_show = show, .on_hide = hide,
};
CHRONVS_REGISTER_APP(app)
