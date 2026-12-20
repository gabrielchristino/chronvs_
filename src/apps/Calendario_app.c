#include "apps/app_catalog.h"

#include <stdio.h>
#include <stdlib.h>
#include "core/calendar.h"
#include "services/rtc_service.h"
#include "services/Relogio_service.h"
#include "apps/Calendario_reminders.h"
#ifdef CHRONVS_COMPACT_C3
#include "apps/Calendario_phone.h"
#include "services/phone_calendar.h"
static uint32_t phone_days, phone_revision;
#endif
#include "ui/Relogio_widgets.h"
#include "ui/app_input.h"
#include "ui/Notas_font.h"
#include "ui/system_ui.h"

enum { CELL_W = 42, CELL_H = 29, GRID_X = 59, GRID_Y = 154 };
enum { CELL_PX_W = CHRONVS_PX(CELL_W), CELL_PX_H = CHRONVS_PX(CELL_H) };
static const char *months[] = {"Janeiro", "Fevereiro", "Março", "Abril", "Maio", "Junho",
    "Julho", "Agosto", "Setembro", "Outubro", "Novembro", "Dezembro"};
static const char *weekdays[] = {"Domingo", "Segunda-feira", "Terça-feira", "Quarta-feira",
    "Quinta-feira", "Sexta-feira", "Sábado"};
static lv_obj_t *month_page, *detail_page, *grid, *month_label, *year_label;
static lv_obj_t *today_button, *unavailable;
static lv_obj_t *detail_day, *detail_month, *detail_weekday, *distance_label;
static lv_timer_t *refresh;
static chronvs_time_t today;
static int year, month, selected_day;
static bool visible, detail, was_off, dirty, reset_month;
static uint32_t read_tick;
static uint32_t reminder_revision;
static void render(void);
static void poll(lv_timer_t *timer);
static void back(void) {
    if (detail) { detail = false; render(); }
    else chronvs_app_open("apps");
}
static void change_month(int direction) {
    if (detail || chronvs_system_ui_display_is_off()) return;
    if (chronvs_calendar_step(&year, &month, direction)) render();
}
static chronvs_ui_app_input_t input = {.back = back, .vertical = change_month};

static void hidden(lv_obj_t *obj, bool hide) {
    if (hide) lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_clear_flag(obj, LV_OBJ_FLAG_HIDDEN);
}

static void disabled(lv_obj_t *obj, bool disable) {
    if (disable) lv_obj_add_state(obj, LV_STATE_DISABLED);
    else lv_obj_clear_state(obj, LV_STATE_DISABLED);
}

static void draw_grid(lv_event_t *event) {
    if (!year) return;
    lv_area_t bounds;
    lv_obj_get_coords(grid, &bounds);
    lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(event);
    int first = chronvs_calendar_weekday(year, month, 1);
    int count = chronvs_calendar_days(year, month);
    for (int day = 1; day <= count; ++day) {
        int slot = first + day - 1;
        int x = bounds.x1 + (slot % 7) * CELL_PX_W;
        int y = bounds.y1 + (slot / 7) * CELL_PX_H;
        bool current = today.valid && year == 2000 + today.year && month == today.month && day == today.day;
        if (current) {
            lv_draw_rect_dsc_t circle;
            lv_draw_rect_dsc_init(&circle);
            circle.bg_color = lv_color_hex(CHRONVS_UI_ACCENT);
            circle.radius = LV_RADIUS_CIRCLE;
            lv_area_t area = {x + CHRONVS_PX(7), y, x + CHRONVS_PX(34), y + CHRONVS_PX(27)};
            lv_draw_rect(ctx, &circle, &area);
        }
        char text[12]; snprintf(text, sizeof(text), "%d", day);
        lv_draw_label_dsc_t label;
        lv_draw_label_dsc_init(&label);
        label.font = CHRONVS_FONT_18;
        label.align = LV_TEXT_ALIGN_CENTER;
        label.color = lv_color_hex(current ? CHRONVS_UI_PANEL : CHRONVS_UI_TEXT);
        lv_area_t area = {x, y + CHRONVS_PX(3), x + CELL_PX_W - 1, y + CELL_PX_H - 1};
        lv_draw_label(ctx, &label, &area, text, NULL);
        bool reminder = false;
        for (unsigned i=0; i<CHRONVS_REMINDER_LIMIT && !reminder; ++i) {
            const chronvs_reminder_t *r=chronvs_reminder_get(i);
            reminder = r && !r->done && 2000+r->year==year && r->month==month && r->day==day;
        }
        bool phone = false;
#ifdef CHRONVS_COMPACT_C3
        phone = (phone_days >> day) & 1;
#endif
        /* Accent dot: local reminder. Light dot: phone event. Both side by side. */
        for (int kind = 0; kind < 2; ++kind) {
            if (!(kind ? phone : reminder)) continue;
            const int left = reminder && phone ? (kind ? 24 : 15) : 19;
            lv_draw_rect_dsc_t dot; lv_draw_rect_dsc_init(&dot);
            dot.bg_color=lv_color_hex(current ? CHRONVS_UI_PANEL : kind ? CHRONVS_UI_TEXT : CHRONVS_UI_ACCENT);
            dot.radius=LV_RADIUS_CIRCLE;
            lv_area_t mark={x + CHRONVS_PX(left),y + CHRONVS_PX(24),x + CHRONVS_PX(left + 3),y + CHRONVS_PX(27)};
            lv_draw_rect(ctx,&dot,&mark);
        }
    }
}

static void select_date(lv_event_t *event) {
    (void)event;
    if (input.consumed || chronvs_system_ui_display_is_off() || !year) return;
    lv_indev_t *indev = lv_indev_get_act();
    if (!indev) return;
    lv_point_t point; lv_indev_get_point(indev, &point);
    /* Small drags must not select a different date on release. */
    if (abs(point.x - input.start.x) > CHRONVS_PX(12) || abs(point.y - input.start.y) > CHRONVS_PX(12)) return;
    lv_area_t bounds; lv_obj_get_coords(grid, &bounds);
    int x = point.x - bounds.x1, y = point.y - bounds.y1;
    if (x < 0 || x >= 7 * CELL_PX_W || y < 0 || y >= 6 * CELL_PX_H) return;
    int day = y / CELL_PX_H * 7 + x / CELL_PX_W - chronvs_calendar_weekday(year, month, 1) + 1;
    if (!chronvs_calendar_valid(year, month, day)) return;
    selected_day = day;
    detail = true;
    render();
}

static void go_today(lv_event_t *event) {
    (void)event;
    if (input.consumed || chronvs_system_ui_display_is_off()) return;
    lv_indev_t *indev = lv_indev_get_act();
    if (indev) {
        lv_point_t point; lv_indev_get_point(indev, &point);
        if (abs(point.x - input.start.x) > CHRONVS_PX(12) || abs(point.y - input.start.y) > CHRONVS_PX(12)) return;
    }
    dirty = reset_month = true;
    poll(refresh);
}

static void render(void) {
    hidden(month_page, detail);
    hidden(detail_page, !detail);
    if (detail) {
        char text[64];
        snprintf(text, sizeof(text), "%02d", selected_day);
        lv_label_set_text(detail_day, text);
        snprintf(text, sizeof(text), "%s de %d", months[month - 1], year);
        lv_label_set_text(detail_month, text);
        lv_label_set_text(detail_weekday, weekdays[chronvs_calendar_weekday(year, month, selected_day)]);
        if (!today.valid) snprintf(text, sizeof(text), "Data atual indisponível");
        else {
            int delta = chronvs_calendar_ordinal(year, month, selected_day) -
                chronvs_calendar_ordinal(2000 + today.year, today.month, today.day);
            if (!delta) snprintf(text, sizeof(text), "Hoje");
            else if (delta == 1) snprintf(text, sizeof(text), "Amanhã");
            else if (delta == -1) snprintf(text, sizeof(text), "Ontem");
            else if (delta > 0) snprintf(text, sizeof(text), "Daqui a %d dias", delta);
            else snprintf(text, sizeof(text), "Há %d dias", -delta);
        }
        lv_label_set_text(distance_label, text);
        return;
    }
    hidden(grid, !year);
#ifdef CHRONVS_COMPACT_C3
    phone_revision = chronvs_phone_calendar_revision();
    phone_days = year ? chronvs_Calendario_phone_month_mask(year, month) : 0;
#endif
    hidden(unavailable, today.valid);
    disabled(today_button, !today.valid);
    if (year) {
        char text[12]; snprintf(text, sizeof(text), "%d", year);
        lv_label_set_text(month_label, months[month - 1]);
        lv_label_set_text(year_label, text);
    } else {
        lv_label_set_text(month_label, "Sem data");
        lv_label_set_text(year_label, "--");
    }
    lv_obj_invalidate(grid);
}

static void poll(lv_timer_t *timer) {
    (void)timer;
    if (!visible) return;
    if (chronvs_system_ui_display_is_off()) { was_off = true; return; }
    chronvs_Calendario_reminders_poll();
#ifdef CHRONVS_COMPACT_C3
    chronvs_Calendario_phone_poll();
    if (phone_revision != chronvs_phone_calendar_revision()) {
        phone_revision = chronvs_phone_calendar_revision();
        if (year) phone_days = chronvs_Calendario_phone_month_mask(year, month);
        lv_obj_invalidate(grid);
    }
#endif
    if (reminder_revision != chronvs_reminder_revision()) {
        reminder_revision = chronvs_reminder_revision();
        lv_obj_invalidate(grid);
    }
    if (!dirty && !was_off && lv_tick_elaps(read_tick) < 60000) return;
    chronvs_time_t now = {0};
    chronvs_Relogio_time(&now);
    bool changed = now.valid != today.valid || now.year != today.year ||
        now.month != today.month || now.day != today.day;
    today = now;
    if (today.valid && (reset_month || !year)) {
        year = 2000 + today.year; month = today.month;
        reset_month = false;
        changed = true;
    }
    if (changed || dirty) render();
    dirty = was_off = false;
    read_tick = lv_tick_get();
}

static void draw_icon(lv_event_t *event) {
    lv_area_t a; lv_obj_get_coords(lv_event_get_target(event), &a);
    int x = a.x1 + (lv_area_get_width(&a) - CHRONVS_PX(34)) / 2;
    int y = a.y1 + (lv_area_get_height(&a) - CHRONVS_PX(36)) / 2;
    lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(event);
    /* Bound page with a folded corner and one large date, never a key grid. */
    static const lv_point_t outline[] = {
        {0, 5}, {33, 5}, {33, 27}, {25, 35}, {0, 35}, {0, 5},
    };
    lv_draw_line_dsc_t line; lv_draw_line_dsc_init(&line);
    line.color = lv_color_hex(CHRONVS_UI_ACCENT); line.width = CHRONVS_PX(2);
    line.round_start = line.round_end = true;
    for (unsigned i = 1; i < sizeof(outline) / sizeof(outline[0]); ++i) {
        lv_point_t p = {x + CHRONVS_PX(outline[i-1].x), y + CHRONVS_PX(outline[i-1].y)};
        lv_point_t q = {x + CHRONVS_PX(outline[i].x), y + CHRONVS_PX(outline[i].y)};
        lv_draw_line(ctx, &line, &p, &q);
    }
    lv_point_t p = {x, y + CHRONVS_PX(12)}, q = {x + CHRONVS_PX(33), y + CHRONVS_PX(12)};
    lv_draw_line(ctx, &line, &p, &q);
    p = (lv_point_t){x + CHRONVS_PX(25), y + CHRONVS_PX(35)}; q = (lv_point_t){x + CHRONVS_PX(25), y + CHRONVS_PX(27)};
    lv_draw_line(ctx, &line, &p, &q);
    p = (lv_point_t){x + CHRONVS_PX(33), y + CHRONVS_PX(27)};
    lv_draw_line(ctx, &line, &q, &p);
    line.color = lv_color_hex(CHRONVS_UI_TEXT);
    for (int col = 0; col < 2; ++col) {
        p = (lv_point_t){x + CHRONVS_PX(8 + col * 17), y};
        q = (lv_point_t){p.x, y + CHRONVS_PX(7)};
        lv_draw_line(ctx, &line, &p, &q);
    }
    lv_draw_label_dsc_t date; lv_draw_label_dsc_init(&date);
    date.font = CHRONVS_FONT_18;
    date.color = lv_color_hex(CHRONVS_UI_TEXT);
    date.align = LV_TEXT_ALIGN_CENTER;
    lv_area_t number = {x + CHRONVS_PX(2), y + CHRONVS_PX(13), x + CHRONVS_PX(28), y + CHRONVS_PX(34)};
    lv_draw_label(ctx, &date, &number, "31", NULL);
}

static void create_icon(lv_obj_t *parent) {
    lv_obj_add_event_cb(parent, draw_icon, LV_EVENT_DRAW_MAIN, NULL);
}

static lv_obj_t *label(lv_obj_t *parent, const char *text, int y, int width, const lv_font_t *font) {
    lv_obj_t *obj = chronvs_Relogio_label(parent, text, y, font);
    lv_obj_set_width(obj, CHRONVS_PX(width));
    lv_obj_set_style_text_align(obj, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(obj, LV_LABEL_LONG_CLIP);
    return obj;
}

static void open_reminders(lv_event_t *event) {
    if (input.consumed || chronvs_system_ui_display_is_off()) return;
    chronvs_Calendario_reminders_open(lv_obj_get_parent(lv_event_get_target(event)), year, month, selected_day);
}

#ifdef CHRONVS_COMPACT_C3
static void open_phone_events(lv_event_t *event) {
    if (input.consumed || chronvs_system_ui_display_is_off()) return;
    chronvs_Calendario_phone_open(lv_obj_get_parent(lv_event_get_target(event)), year, month, selected_day);
}
#endif

static lv_obj_t *create(lv_obj_t *parent) {
    lv_obj_t *root = lv_obj_create(parent); chronvs_Relogio_surface(root);
    month_page = lv_obj_create(root); chronvs_Relogio_surface(month_page);
    detail_page = lv_obj_create(root); chronvs_Relogio_surface(detail_page);
    month_label = label(month_page, "", 68, 150, &chronvs_Notas_font);
    year_label = label(month_page, "", 95, 100, CHRONVS_FONT_18);
    static const char *short_days[] = {"D", "S", "T", "Q", "Q", "S", "S"};
    for (int i = 0; i < 7; ++i) {
        lv_obj_t *day = label(month_page, short_days[i], 132, CELL_W, CHRONVS_FONT_12);
        lv_obj_set_align(day, LV_ALIGN_TOP_LEFT);
        lv_obj_set_pos(day, CHRONVS_PX(GRID_X) + i * CELL_PX_W, CHRONVS_PX(132));
        lv_obj_set_style_text_color(day, lv_color_hex(CHRONVS_UI_TEXT_DIM), 0);
    }
    grid = lv_obj_create(month_page);
    lv_obj_remove_style_all(grid);
    lv_obj_set_pos(grid, CHRONVS_PX(GRID_X), CHRONVS_PX(GRID_Y));
    lv_obj_set_size(grid, 7 * CELL_PX_W, 6 * CELL_PX_H);
    lv_obj_clear_flag(grid, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(grid, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(grid, draw_grid, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_add_event_cb(grid, select_date, LV_EVENT_CLICKED, NULL);
    today_button = chronvs_Relogio_action(month_page, "Hoje", 0, 342, CHRONVS_UI_ACTION_WIDTH, false, go_today, 0);
    unavailable = label(month_page, "RTC indisponivel", 328, 220, CHRONVS_FONT_12);
    detail_day = label(detail_page, "", 115, 200, CHRONVS_FONT_48);
    detail_month = label(detail_page, "", 184, 290, &chronvs_Notas_font);
    detail_weekday = label(detail_page, "", 223, 290, &chronvs_Notas_font);
    distance_label = label(detail_page, "", 281, 290, &chronvs_Notas_font);
    lv_obj_set_style_text_color(distance_label, lv_color_hex(CHRONVS_UI_ACCENT), 0);
#ifdef CHRONVS_COMPACT_C3
    chronvs_Relogio_action(detail_page, "Lembretes", -66, 314, CHRONVS_UI_PAIR_WIDTH, false, open_reminders, 0);
    chronvs_Relogio_action(detail_page, "Celular", 66, 314, CHRONVS_UI_PAIR_WIDTH, true, open_phone_events, 0);
#else
    chronvs_Relogio_action(detail_page, "Lembretes", 0, 330, 180, false, open_reminders, 0);
#endif
    chronvs_ui_app_input_bind(root, &input);
    if (!refresh) refresh = lv_timer_create(poll, 20, NULL); /* Kept across screens. */
    lv_timer_pause(refresh);
    hidden(detail_page, true);
    return root;
}

static void show(void) {
#ifdef CHRONVS_COMPACT_C3
    const bool phone_open = chronvs_Calendario_phone_active();
#else
    const bool phone_open = false;
#endif
    if (chronvs_Calendario_reminders_active() || phone_open) {
        visible = dirty = true;
        lv_timer_resume(refresh); poll(refresh); return;
    }
    visible = dirty = reset_month = true;
    detail = false;
    input.consumed = false;
    lv_timer_resume(refresh);
    poll(refresh);
}

static void hide(void) {
    visible = false;
    lv_timer_pause(refresh);
}

const chronvs_app_t chronvs_Calendario_app = {
    .id = "Calendario", .name = "Calendario", .launcher_visible = true,
    .create_icon = create_icon, .create = create, .on_show = show, .on_hide = hide,
#ifdef CHRONVS_COMPACT_C3
    .release_on_hide = true,
#endif
};
CHRONVS_REGISTER_APP(chronvs_Calendario_app)
