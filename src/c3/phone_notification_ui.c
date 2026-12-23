/* Phone notifications on the compact C3: arrival card, unread list after
 * waking, shared list/detail/reply viewer. */
#include "c3/phone_notification_ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "c3/phone_call.h"
#include "c3/phone_photo.h"
#include "c3/phone_time.h"
#include "c3/sleep_schedule.h"
#include "c3/text_composer.h"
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

typedef enum { LIST, DETAIL, REPLY, PHOTO } view_t;
/* Longest side of the picture inside the detail; a tap opens it at 1:1. */
enum { DETAIL_PHOTO_SIDE = 160 };
static lv_obj_t *host, *page, *status;
static view_t view, top;
static bool unread_only, reply_queued;
static int32_t ids[CHRONVS_PHONE_NOTIFICATION_LIMIT], draft_id = -1;
static unsigned id_count;
static chronvs_phone_notification_t current;
/* Main-task scratch copy for list rows and the arrival card (off the stack). */
static chronvs_phone_notification_t scratch;
static void (*close_cb)(void);
static uint32_t shown_revision, shown_photos;
/* Picture of the detail page, drawn from memory-mapped flash. */
static lv_img_dsc_t photo;
static bool photo_shown;
static chronvs_reply_state_t shown_reply;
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
    return chronvs_Relogio_text(page, caption, y, width, font, LV_LABEL_LONG_DOT);
}

/* ---- Delete: drag right to left on a row or on the detail ------------- */

static void delete_now(intptr_t id);
static chronvs_ui_swipe_delete_t swipe_delete = {.remove = delete_now, .gestures = {&input, &scroll_input}};

static void delete_now(intptr_t id) {
    if (!page) return;
    const int32_t delete_id = (int32_t)id;
    chronvs_phone_notifications_delete(delete_id);
    chronvs_phone_photo_forget(delete_id);
    ESP_LOGD(TAG, "Notification %ld deleted on the watch", (long)delete_id);
    unsigned kept = 0;
    for (unsigned i = 0; i < id_count; ++i)
        if (ids[i] != delete_id) ids[kept++] = ids[i];
    id_count = kept;
    if (view == DETAIL && top == DETAIL) { finish(); return; }
    if (unread_only && !id_count) { finish(); return; }
    view = LIST;
    rebuild();
}

static void bind_delete(lv_obj_t *obj, int32_t id) { chronvs_ui_swipe_delete_bind(obj, &swipe_delete, id); }

static void open_row(lv_event_t *event) {
    if (touch_consumed()) return;
    if (!chronvs_phone_notifications_get((int32_t)(intptr_t)lv_event_get_user_data(event), &current)) return;
    view = DETAIL;
    rebuild();
}

/* Maps the picture of the current notification into an lv_img, shrunk so its
 * longest side fits max_side; NULL if it has none. */
static lv_obj_t *photo_image(lv_obj_t *parent, unsigned max_side) {
    uint16_t width, height;
    const void *pixels = chronvs_phone_photo_map(current.id, &width, &height);
    photo_shown = pixels != NULL;
    if (!pixels) return NULL;
    photo = (lv_img_dsc_t){
        .header = {.cf = LV_IMG_CF_TRUE_COLOR, .w = width, .h = height},
        .data_size = (uint32_t)width * height * 2u,
        .data = pixels,
    };
    lv_obj_t *image = lv_img_create(parent);
    lv_img_set_src(image, &photo);
    const unsigned side = width > height ? width : height;
    if (side > max_side) {
        lv_img_set_zoom(image, (uint16_t)(LV_IMG_ZOOM_NONE * max_side / side));
        lv_img_set_size_mode(image, LV_IMG_SIZE_MODE_REAL); /* Layout uses the shrunk size. */
    }
    return image;
}

static void open_photo(lv_event_t *event) {
    (void)event;
    if (touch_consumed()) return;
    view = PHOTO;
    rebuild();
}

static void close_photo(lv_event_t *event) {
    (void)event;
    if (touch_consumed()) return;
    back();
}

/* The picture alone at 1:1 (up to the whole 240 px screen). A tap or a right
 * swipe returns to the detail. */
static void photo_page(void) {
    lv_obj_t *image = photo_image(page, CHRONVS_PHONE_PHOTO_MAX_SIDE);
    if (image) {
        lv_obj_center(image);
        lv_obj_clear_flag(image, LV_OBJ_FLAG_CLICKABLE);
    } else {
        label("Foto indisponível", 196, 260, &chronvs_Notas_font);
    }
    lv_obj_add_event_cb(page, close_photo, LV_EVENT_CLICKED, NULL);
}

static void start_reply(lv_event_t *event) {
    (void)event;
    if (touch_consumed()) {
        ESP_LOGD(TAG, "Reply tap ignored (gesture)");
        return;
    }
    ESP_LOGD(TAG, "Reply keyboard for notification %ld", (long)current.id);
    if (draft_id != current.id) {
        chronvs_text_composer_load("");
        draft_id = current.id;
    }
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
    lv_obj_t *image = photo_image(box, DETAIL_PHOTO_SIDE);
    if (image) {
        /* Picture above the text; both scroll together inside the box. */
        lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(box, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_row(box, CHRONVS_PX(10), 0);
        lv_obj_add_flag(image, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(image, open_photo, LV_EVENT_CLICKED, NULL);
    }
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

/* ---- Reply: the shared text composer --------------------------------- */

static const char *send_reply(const char *message) {
    if (compose_done) {
        const char *problem = compose_done(message);
        if (!problem) finish();
        return problem;
    }
    const int32_t target = chronvs_phone_notifications_reply_target(current.id);
    if (target < 0) return "Já respondida";
    if (!chronvs_c3_phone_reply(target, message)) return "Aguarde o envio anterior";
    chronvs_phone_notifications_mark_replied(target);
    ESP_LOGI(TAG, "Reply queued for notification %ld via %ld", (long)current.id, (long)target);
    reply_queued = true;
    draft_id = -1;
    view = DETAIL;
    rebuild();
    return NULL;
}

static void reply_page(void) {
    char title[120];
    if (compose_done) snprintf(title, sizeof(title), "%s", compose_title);
    else snprintf(title, sizeof(title), "Responder a %s", current.title[0] ? current.title : current.source);
    chronvs_text_composer_create(page, title, char_limit, compose_done ? "Escreva o texto" : "Escreva a resposta",
                                 send_reply, back);
}

static void rebuild(void) {
    /* The swipe that led here set a "consumed" flag; it belongs to that
     * contact, not to the new page's first tap. */
    input.consumed = scroll_input.consumed = false;
    if (page) lv_obj_del(page);
    chronvs_phone_photo_unmap(); /* After the old page and its image are gone. */
    photo_shown = false;
    page = lv_obj_create(host);
    chronvs_Relogio_surface(page);
    lv_obj_add_flag(page, LV_OBJ_FLAG_CLICKABLE);
    chronvs_ui_app_input_bind(page, &input);
    status = NULL;
    /* The page was bound while empty; each page binds its clickable subtrees once. */
    const int64_t started_us = esp_timer_get_time();
    if (view == LIST) list_page();
    else if (view == DETAIL) detail_page();
    else if (view == PHOTO) photo_page();
    else reply_page();
    ESP_LOGD(TAG, "%s page built in %lld ms", view == LIST ? "List" : view == DETAIL ? "Detail" : view == PHOTO ? "Photo" : "Reply",
             (esp_timer_get_time() - started_us) / 1000);
    shown_revision = chronvs_phone_notifications_revision();
    shown_photos = chronvs_phone_photo_revision();
}

static void finish(void) {
    if (unread_only)
        for (unsigned i = 0; i < id_count; ++i) chronvs_phone_notifications_mark_read(ids[i]);
    void (*callback)(void) = close_cb;
    chronvs_notification_view_close();
    if (callback) callback();
}

static void back(void) {
    if (view == REPLY && chronvs_text_composer_close_emoji()) return;
    if (view == REPLY && compose_done) { finish(); return; }
    if (view == REPLY || view == PHOTO) view = DETAIL;
    else if (view == DETAIL && top == LIST) view = LIST;
    else { finish(); return; }
    rebuild();
}

static void view_poll(lv_timer_t *timer) {
    (void)timer;
    if (!page || chronvs_system_ui_display_is_off()) return;
    if (view == REPLY) chronvs_text_composer_poll();
    if (view == LIST && shown_revision != chronvs_phone_notifications_revision()) {
        if (!unread_only) id_count = chronvs_phone_notifications_ids(ids, CHRONVS_PHONE_NOTIFICATION_LIMIT, false);
        rebuild();
    }
    /* A picture decoded while its detail is open (it follows the text). */
    if (view == DETAIL && !photo_shown && shown_photos != chronvs_phone_photo_revision()) {
        shown_photos = chronvs_phone_photo_revision();
        uint16_t width, height;
        if (chronvs_phone_photo_map(current.id, &width, &height)) rebuild();
        else chronvs_phone_photo_unmap();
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
    chronvs_phone_photo_unmap();
    photo_shown = false;
    page = status = NULL;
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
    chronvs_text_composer_load(initial);
    draft_id = -1; /* The notification draft shares the composer. */
    id_count = 0;
    view = top = REPLY;
    if (!view_timer) view_timer = lv_timer_create(view_poll, 100, NULL);
    lv_timer_resume(view_timer);
    rebuild();
}

static bool view_active(void) { return page != NULL; }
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
    ESP_LOGD(TAG, "Card %ld dismissed by swipe", (long)card_id);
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
        ESP_LOGD(TAG, "Card tap ignored (%s)", card_input.consumed ? "swipe" : "display off");
        return;
    }
    const int32_t id = card_id;
    ESP_LOGD(TAG, "Card %ld tapped: opening detail", (long)id);
    card_close();
    if (view_active()) view_show_detail(id);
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
        /* At night a dark display stays dark; the overlay shows the unread
         * ones when the user lights it. */
        const bool quiet = chronvs_sleep_night() && chronvs_system_ui_display_is_off();
        if (!quiet && !blocked() && !(page && view == REPLY)) {
            const bool off = chronvs_system_ui_display_is_off();
            const bool woke = card ? card_woke : off;
            card_show(latest);
            card_woke = woke;
            chronvs_system_ui_notify_activity();
            card_until_us = now + CARD_MS * 1000LL;
            ESP_LOGD(TAG, "Showing notification %ld (display was %s)", (long)latest, off ? "off" : "on");
        }
    }
    if (card && now >= card_until_us) {
        const bool woke = card_woke;
        ESP_LOGD(TAG, "Card %ld timed out", (long)card_id);
        card_close();
        /* Leave the screen as the notification found it. */
        if (woke) chronvs_system_ui_display_sleep();
    }
    const bool off = chronvs_system_ui_display_is_off();
    if (card && off) card_close();
    if (was_off && !off && !card && !overlay && !view_active() && !blocked()) {
        int32_t unread[CHRONVS_PHONE_NOTIFICATION_LIMIT];
        const unsigned count = chronvs_phone_notifications_ids(unread, CHRONVS_PHONE_NOTIFICATION_LIMIT, true);
        if (count) overlay_open(count == 1 ? unread[0] : -1);
    }
    was_off = chronvs_system_ui_display_is_off();
}
