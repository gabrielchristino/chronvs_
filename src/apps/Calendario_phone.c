/* Read-only list of Gadgetbridge calendar events for one day (compact C3). */
#include "apps/Calendario_phone.h"

#include <stdio.h>
#include "core/calendar.h"
#include "services/phone_calendar.h"
#include "ui/Notas_font.h"
#include "ui/Relogio_widgets.h"
#include "ui/app_input.h"
#include "ui/system_ui.h"

typedef enum { LIST, ITEM } view_t;
static view_t view;
static lv_obj_t *root, *page;
static int year, month, day;
static chronvs_phone_event_t selected;
static uint32_t revision, refresh_tick;
static void back(void);
static chronvs_ui_app_input_t input = {.back = back};
/* The list owns vertical drags; right swipes still go back. */
static chronvs_ui_app_input_t list_input = {.back = back};
static void rebuild(void);

/* First and last local day ordinals covered by an event. */
static bool event_days(const chronvs_phone_event_t *e, int *first, int *last) {
    chronvs_time_t start, end;
    const uint32_t length = e->all_day && !e->duration ? 86400 : e->duration;
    if (!chronvs_phone_calendar_local(e->start, e->all_day, &start) ||
        !chronvs_phone_calendar_local(e->start + (length ? length - 1 : 0), e->all_day, &end)) return false;
    *first = chronvs_calendar_ordinal(2000 + start.year, start.month, start.day);
    *last = chronvs_calendar_ordinal(2000 + end.year, end.month, end.day);
    return true;
}

uint32_t chronvs_Calendario_phone_month_mask(int y, int m) {
    const int month_first = chronvs_calendar_ordinal(y, m, 1);
    const int month_last = month_first + chronvs_calendar_days(y, m) - 1;
    uint32_t mask = 0;
    chronvs_phone_event_t e;
    for (unsigned i = 0; chronvs_phone_calendar_get(i, &e); ++i) {
        int first, last;
        if (!event_days(&e, &first, &last)) continue;
        if (first < month_first) first = month_first;
        if (last > month_last) last = month_last;
        for (int d = first; d <= last; ++d) mask |= 1u << (d - month_first + 1);
    }
    return mask;
}

static void when(const chronvs_phone_event_t *e, char *text, size_t size, bool detail) {
    chronvs_time_t start, end;
    int first, last;
    const int target = chronvs_calendar_ordinal(year, month, day);
    if (e->all_day || !event_days(e, &first, &last) ||
        !chronvs_phone_calendar_local(e->start, false, &start) ||
        !chronvs_phone_calendar_local(e->start + e->duration, false, &end)) {
        snprintf(text, size, "Dia todo");
    } else if (detail) {
        if (!e->duration) snprintf(text, size, "%02u:%02u", start.hour, start.minute);
        else if (first == last) snprintf(text, size, "%02u:%02u - %02u:%02u",
                                         start.hour, start.minute, end.hour, end.minute);
        else snprintf(text, size, "%02u/%02u %02u:%02u - %02u/%02u %02u:%02u", start.day, start.month,
                      start.hour, start.minute, end.day, end.month, end.hour, end.minute);
    } else if (first == target) {
        snprintf(text, size, "%02u:%02u", start.hour, start.minute);
    } else if (last == target) {
        snprintf(text, size, "até %02u:%02u", end.hour, end.minute);
    } else {
        snprintf(text, size, "Dia todo");
    }
}

static lv_obj_t *label(const char *caption, int y, int width, const lv_font_t *font) {
    lv_obj_t *obj = chronvs_Relogio_label(page, caption, y, font);
    lv_obj_set_width(obj, CHRONVS_PX(width));
    lv_obj_set_style_text_align(obj, LV_TEXT_ALIGN_CENTER, 0);
    return obj;
}

static void open_item(lv_event_t *event) {
    if (input.consumed || list_input.consumed || chronvs_system_ui_display_is_off()) return;
    if (!chronvs_phone_calendar_get((uintptr_t)lv_event_get_user_data(event), &selected)) return;
    view = ITEM;
    rebuild();
}

static void back(void) {
    if (view == ITEM) {
        view = LIST;
        rebuild();
        return;
    }
    lv_obj_del(root);
    root = page = NULL;
}

static void rebuild(void) {
    revision = chronvs_phone_calendar_revision();
    if (page) lv_obj_del(page);
    page = lv_obj_create(root);
    chronvs_Relogio_surface(page);
    lv_obj_add_flag(page, LV_OBJ_FLAG_CLICKABLE);
    chronvs_ui_app_input_bind(page, &input);
    lv_obj_t *list = NULL;
    char text[96];
    snprintf(text, sizeof(text), "%02d/%02d/%04d", day, month, year);
    label(text, 58, 180, CHRONVS_FONT_18);
    lv_obj_t *source = label("Celular", 84, 180, CHRONVS_FONT_14);
    lv_obj_set_style_text_color(source, lv_color_hex(CHRONVS_UI_TEXT_DIM), 0);
    if (view == LIST) {
        list = lv_obj_create(page);
        lv_obj_remove_style_all(list);
        lv_obj_set_size(list, CHRONVS_PX(280), CHRONVS_PX(236));
        lv_obj_align(list, LV_ALIGN_TOP_MID, 0, CHRONVS_PX(110));
        lv_obj_set_scroll_dir(list, LV_DIR_VER);
        const int target = chronvs_calendar_ordinal(year, month, day);
        unsigned rows = 0;
        chronvs_phone_event_t e;
        for (unsigned i = 0; chronvs_phone_calendar_get(i, &e); ++i) {
            int first, last;
            if (!event_days(&e, &first, &last) || first > target || target > last) continue;
            char time[24];
            when(&e, time, sizeof(time), false);
            snprintf(text, sizeof(text), "%s  %s", time, e.title);
            lv_obj_t *row = chronvs_Relogio_button(list, text, 0, rows++ * 64, 276, 54, open_item, i);
            lv_obj_t *name = lv_obj_get_child(row, 0);
            lv_obj_set_width(name, CHRONVS_PX(244));
            lv_obj_set_style_text_font(name, &chronvs_Notas_font, 0);
            lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
            lv_obj_center(name);
        }
        if (!rows) label("Nenhum evento do celular", 190, 260, &chronvs_Notas_font);
    } else {
        lv_obj_t *title = label(selected.title, 116, 280, &chronvs_Notas_font);
        lv_obj_set_height(title, CHRONVS_PX(84));
        lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
        when(&selected, text, sizeof(text), true);
        lv_obj_t *time = label(text, 214, 300, selected.duration && !selected.all_day ? CHRONVS_FONT_18 : CHRONVS_FONT_24);
        lv_obj_set_style_text_color(time, lv_color_hex(CHRONVS_UI_ACCENT), 0);
        lv_obj_t *place = label(selected.location, 262, 280, &chronvs_Notas_font);
        lv_obj_set_height(place, lv_font_get_line_height(&chronvs_Notas_font));
        lv_label_set_long_mode(place, LV_LABEL_LONG_DOT);
        label("Edite no celular", 330, 220, CHRONVS_FONT_12);
    }
    /* Bind each new subtree once; the page itself was bound while empty. */
    for (unsigned i = 0; i < lv_obj_get_child_cnt(page); ++i) {
        lv_obj_t *child = lv_obj_get_child(page, i);
        chronvs_ui_app_input_bind(child, child == list ? &list_input : &input);
    }
    refresh_tick = lv_tick_get();
}

/* Also runs when Calendario releases its screen with this view open. */
static void forget(lv_event_t *event) {
    (void)event;
    root = page = NULL;
}

void chronvs_Calendario_phone_open(lv_obj_t *parent, int y, int m, int d) {
    if (root) return;
    year = y;
    month = m;
    day = d;
    root = lv_obj_create(parent);
    chronvs_Relogio_surface(root);
    lv_obj_add_event_cb(root, forget, LV_EVENT_DELETE, NULL);
    view = LIST;
    rebuild();
}

bool chronvs_Calendario_phone_active(void) { return root != NULL; }

void chronvs_Calendario_phone_poll(void) {
    if (!root || chronvs_system_ui_display_is_off() || lv_tick_elaps(refresh_tick) < 250) return;
    refresh_tick = lv_tick_get();
    if (revision == chronvs_phone_calendar_revision()) return;
    if (view == ITEM) {
        /* Leave the detail when the phone removes or changes the event. */
        chronvs_phone_event_t e;
        bool same = false;
        for (unsigned i = 0; chronvs_phone_calendar_get(i, &e); ++i)
            if (e.id == selected.id) { same = true; selected = e; break; }
        if (!same) view = LIST;
    }
    rebuild();
}
