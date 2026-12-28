/* Renders the watch's screens on the PC with the firmware's own LVGL code
 * and configuration (240 x 240, RGB565), into BMP files:
 *   watch.bmp, apps_0.bmp, apps_1.bmp ... (launcher pages), <app id>.bmp
 * Hardware, Bluetooth and storage calls are stubbed (stubs/ and the
 * generated host_stubs.c); screens show what they show after a fresh flash
 * with no phone. Run with tests/run_ui_render.ps1. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ui/system_ui.h"
#include "services/phone_calendar.h"
#include <time.h>
#include "lvgl.h"
#include "apps/app_catalog.h"
#include "apps/watch_app.h"
#include "core/app_manager.h"
#include "ui/layout.h"
#include "ui/icon_draw.h"
#include "ui/top_clock.h"
#include "c3/text_composer.h"
#include "services/Notas_service.h"
#include "services/Relogio_service.h"
#include "services/weather_service.h"
#include "services/watch_face.h"

#define SIZE 240
static lv_color_t frame[SIZE * SIZE];
static lv_color_t strip[SIZE * 60];
static int64_t now_us;
static const char *out_dir = ".";

int64_t esp_timer_get_time(void) { return now_us; }

static void flush(lv_disp_drv_t *driver, const lv_area_t *area, lv_color_t *colors) {
    const int width = lv_area_get_width(area);
    for (int y = area->y1; y <= area->y2; ++y)
        memcpy(&frame[y * SIZE + area->x1], &colors[(y - area->y1) * width], (size_t)width * sizeof(lv_color_t));
    lv_disp_flush_ready(driver);
}

/* Lets timers and animations run for ms of simulated time. */
static void run(unsigned ms) {
    for (unsigned t = 0; t < ms; t += 5) {
        lv_tick_inc(5);
        now_us += 5000;
        lv_timer_handler();
    }
}

static void save(const char *name) {
    lv_obj_invalidate(lv_scr_act());
    lv_refr_now(NULL);
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.bmp", out_dir, name);
    FILE *file = fopen(path, "wb");
    if (!file) {
        fprintf(stderr, "cannot write %s\n", path);
        return;
    }
    const uint32_t row = SIZE * 3, data = row * SIZE;
    uint8_t header[54] = {'B', 'M'};
    const uint32_t fields[] = {54 + data, 0, 54, 40, SIZE, (uint32_t)-SIZE};
    memcpy(header + 2, &fields[0], 4);
    memcpy(header + 10, &fields[2], 4);
    memcpy(header + 14, &fields[3], 4);
    memcpy(header + 18, &fields[4], 4);
    memcpy(header + 22, &fields[5], 4);
    header[26] = 1;
    header[28] = 24;
    fwrite(header, 1, sizeof(header), file);
    for (int i = 0; i < SIZE * SIZE; ++i) {
        const lv_color32_t c = {.full = lv_color_to32(frame[i])};
        const uint8_t bgr[3] = {c.ch.blue, c.ch.green, c.ch.red};
        fwrite(bgr, 1, 3, file);
    }
    fclose(file);
    printf("%s\n", path);
    fflush(stdout);
}

/* Simulated finger, read by LVGL every LV_INDEV_DEF_READ_PERIOD. */
static lv_point_t finger;
static bool finger_down;

static void read_finger(lv_indev_drv_t *driver, lv_indev_data_t *data) {
    (void)driver;
    data->point = finger;
    data->state = finger_down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

/* Drags from (x0, y0) to (x1, y1) in steps of 20 ms, as the touch reports. */
static void drag(int x0, int y0, int x1, int y1, int steps) {
    finger = (lv_point_t){x0, y0};
    finger_down = true;
    run(60);
    for (int i = 1; i <= steps; ++i) {
        finger = (lv_point_t){x0 + (x1 - x0) * i / steps, y0 + (y1 - y0) * i / steps};
        run(20);
    }
    finger_down = false;
    run(400);
}

static lv_obj_t *find_scrollable(lv_obj_t *object) {
    for (uint32_t i = 0; i < lv_obj_get_child_cnt(object); ++i) {
        lv_obj_t *child = lv_obj_get_child(object, (int32_t)i);
        if (lv_obj_has_flag(child, LV_OBJ_FLAG_SCROLLABLE) && lv_obj_get_scroll_bottom(child) > 0) return child;
        lv_obj_t *found = find_scrollable(child);
        if (found) return found;
    }
    return NULL;
}

/* Every launcher icon in its badge, as in the list, four per row. */
static void icon_sheet(void) {
    lv_obj_t *sheet = lv_obj_create(NULL);
    lv_obj_remove_style_all(sheet);
    lv_obj_set_style_bg_color(sheet, lv_color_hex(0x26302B), 0);
    lv_obj_set_style_bg_opa(sheet, LV_OPA_COVER, 0);
    unsigned shown = 0;
    for (size_t i = 0; i < chronvs_app_count(); ++i) {
        const chronvs_app_t *app = chronvs_app_at(i);
        if (!app || !app->launcher_visible || !app->create_icon) continue;
        lv_obj_t *badge = lv_obj_create(sheet);
        lv_obj_remove_style_all(badge);
        lv_obj_set_size(badge, CHRONVS_PX(60), CHRONVS_PX(60));
        lv_obj_set_pos(badge, 30 + (shown % 4) * 48, 36 + (shown / 4) * 56);
        lv_obj_set_style_radius(badge, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(badge, lv_color_hex(CHRONVS_ICON_BADGE), 0);
        lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
        lv_obj_t *icon = lv_obj_create(badge);
        lv_obj_remove_style_all(icon);
        lv_obj_set_size(icon, CHRONVS_PX(44), CHRONVS_PX(44));
        lv_obj_center(icon);
        app->create_icon(icon);
        printf("icon %u: %s\n", shown, app->id);
        ++shown;
    }
    lv_scr_load(sheet);
    run(100);
    save("icons");
}

static const char *taken(const char *text) { (void)text; return NULL; }

/* The reply keyboard and its emoji panel: first, second and last pages, and
 * a text with emoji. */
static void composer_screens(void) {
    lv_obj_t *page = lv_obj_create(lv_scr_act());
    lv_obj_remove_style_all(page);
    lv_obj_set_size(page, SIZE, SIZE);
    lv_obj_set_style_bg_color(page, lv_color_hex(0x0B1510), 0);
    lv_obj_set_style_bg_opa(page, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(page, lv_color_hex(CHRONVS_UI_TEXT), 0);
    chronvs_text_composer_load("");
    chronvs_text_composer_create(page, "Resposta", 120, "", taken, NULL);
    drag(105, 215, 105, 215, 1);
    save("emoji_first");
    drag(120, 200, 120, 150, 5);
    drag(100, 136, 100, 136, 1);
    drag(135, 170, 135, 170, 1);
    save("emoji_second");
    for (int i = 0; i < 30; ++i) drag(120, 200, 120, 150, 5);
    save("emoji_last");
    lv_obj_del(page);
}

int main(int argc, char **argv) {
    if (argc > 1) out_dir = argv[1];
    lv_init();
    static lv_disp_draw_buf_t buffer;
    lv_disp_draw_buf_init(&buffer, strip, NULL, SIZE * 60);
    static lv_disp_drv_t display;
    lv_disp_drv_init(&display);
    display.hor_res = SIZE;
    display.ver_res = SIZE;
    display.flush_cb = flush;
    display.draw_buf = &buffer;
    lv_disp_drv_register(&display);

    static lv_indev_drv_t touch;
    lv_indev_drv_init(&touch);
    touch.type = LV_INDEV_TYPE_POINTER;
    touch.read_cb = read_finger;
    lv_indev_drv_register(&touch);

    chronvs_Relogio_init();
    chronvs_Notas_init();
    chronvs_weather_init();
    const chronvs_time_t clock = {.second = 30, .minute = 9, .hour = 10, .day = 22, .weekday = 2,
                                  .month = 12, .year = 26, .valid = true};
    chronvs_Relogio_observe_time(&clock);
    /* Sample content, made up, so lists show rows. */
    chronvs_Notas_save(0, "Lista de compras\nPao, cafe e frutas");
    chronvs_Notas_save(1, "Ideias para o relogio");
    chronvs_alarm_create(7, 30, 0x3E);
    chronvs_alarm_create(9, 0, 0x41);
    chronvs_app_manager_init(lv_scr_act());
    if (!chronvs_apps_register_all() || !chronvs_app_open("watch")) {
        fprintf(stderr, "apps not registered\n");
        return 1;
    }
    chronvs_top_clock_init();
    run(600);
    save("watch");
    drag(120, 4, 120, 200, 10);
    save("quick_panel");
    drag(142, 63, 142, 63, 1); /* The link mode circle. */
    run(100);
    save("quick_panel_link");
    drag(120, 200, 120, 10, 10);
    chronvs_system_ui_beacon(true);
    run(50);
    save("find_watch");
    chronvs_system_ui_beacon(false);
    run(50);

    chronvs_app_open("apps");
    run(600);
    save("apps_0");
    lv_obj_t *list = find_scrollable(lv_scr_act());
    for (int page = 1; list && page < 8 && lv_obj_get_scroll_bottom(list) > 0; ++page) {
        lv_obj_scroll_by(list, 0, -150, LV_ANIM_OFF);
        run(300);
        char name[16];
        snprintf(name, sizeof(name), "apps_%d", page);
        save(name);
    }

    for (size_t i = 0; i < chronvs_app_count(); ++i) {
        const chronvs_app_t *app = chronvs_app_at(i);
        if (!app || !app->launcher_visible) continue;
        chronvs_app_open(app->id);
        run(600);
        save(app->id);
    }
    /* Ajustes > Sono: the second row, a tap. */
    chronvs_app_open("settings");
    run(300);
    save("settings_list");
    drag(140, 168, 140, 168, 1);
    run(100);
    save("settings_sleep");
    for (int i = 0; i < 4; ++i) { drag(20, 200, 20, 90, 8); run(100); }
    save("settings_sleep_review");
    chronvs_app_open("watch");
    chronvs_app_open("settings");
    run(100);
    drag(140, 120, 140, 120, 1);
    run(100);
    save("settings_time");
    chronvs_app_open("watch");
    chronvs_app_open("settings");
    run(100);
    drag(140, 216, 140, 216, 1); /* The third row. */
    run(100);
    save("settings_link");
    drag(120, 143, 120, 143, 1);
    run(100);
    save("settings_link_screen");
    drag(20, 120, 120, 120, 8);
    run(100);
    save("settings_link_back");
    for (int i = 0; i < 4; ++i) { drag(120, 180, 120, 80, 8); run(400); }
    save("settings_list_end");
    chronvs_app_open("watch");
    chronvs_app_open("settings");
    run(100);
    drag(140, 120, 140, 120, 1);
    run(100);
    for (int i = 0; i < 5; ++i) { drag(20, 200, 20, 90, 8); run(100); }
    save("settings_time_review");
    /* Relógio: stopwatch -> timer -> alarms, swiping up. */
    chronvs_app_open("Relogio");
    run(300);
    drag(120, 180, 120, 60, 8);
    drag(120, 180, 120, 60, 8);
    save("Relogio_alarms");
    /* The phone's ready-made faces (docs/watch-faces.md), with a made-up reading. */
    const chronvs_weather_snapshot_t sample = {.temperature_c = 24, .apparent_temperature_c = 25,
        .minimum_c = 18, .maximum_c = 29, .humidity_percent = 60, .weather_code = 2, .valid = true,
        .from_phone = true, .updated_epoch = 1797926400};
    chronvs_weather_accept_phone(&sample);
    static const struct { const char *file; uint32_t background; const char *spec; } faces[] = {
        {"face_digital", 0x0B1510, "wday,206,118,2,A8B5A2;time,206,196,4,F2F2E9;date,206,262,2,F2B84B;"
                                   "wicon,178,330,40,F2F2E9;temp,238,330,2,D2D8CE;unread,206,52,1,F2B84B"},
        {"face_analog", 0x0B1510, "ring,206,206,198,2B3A33,4;ticks,206,206,186,F2F2E9,18;"
                                  "wday,206,128,1,A8B5A2;date,206,290,2,F2B84B;hands,206,206,150,F2F2E9,E47470"},
        {"face_minimal", 0x000000, "hour,206,160,5,F2B84B;min,206,264,5,F2F2E9;date,206,352,1,8A968A"},
        {"face_photo", 0x0B1510, "photo,206,206,206,0B1510,7;time,206,196,5,FFFFFF;date,206,280,2,FFFFFF"},
        {"face_complications", 0x0B1510, "pbatarc,206,206,196,F2B84B,8;palarm,206,96,1,B7C0B5;"
                                         "time,206,180,4,F2F2E9;event,206,262,2,F2B84B;etitle,206,300,1,F2F2E9;"
                                         "pbat,206,346,1,B7C0B5"},
        {"face_weather", 0x0E1A24, "wicon,206,118,84,F2F2E9;temp,206,206,4,F2F2E9;range,206,262,1,A8C0D0;"
                                   "time,206,320,3,F2B84B"},
    };
    /* A phone calendar event two hours from now, for the event complications. */
    chronvs_phone_calendar_put(&(chronvs_phone_event_t){.id = 1, .start = (uint32_t)time(NULL) + 7200,
                                                       .duration = 3600, .title = "Reunião de equipe do projeto"});
    chronvs_phone_calendar_poll();
    for (size_t i = 0; i < sizeof(faces) / sizeof(faces[0]); ++i) {
        chronvs_watch_face_receive(faces[i].file, faces[i].background, faces[i].spec);
        chronvs_watch_face_poll();
        chronvs_app_open("watch");
        chronvs_watch_app_refresh();
        run(300);
        save(faces[i].file);
    }
    if (getenv("CHRONVS_MEM_PROBE")) {
        /* LVGL heap while typing a note (64-bit here: compare steps, not totals). */
        lv_mem_monitor_t mon;
        chronvs_app_open("watch");
        run(300);
        lv_mem_monitor(&mon);
        printf("probe watch: used %u max %u\n", (unsigned)(mon.total_size - mon.free_size), (unsigned)mon.max_used);
        chronvs_app_open("Notas");
        run(300);
        lv_mem_monitor(&mon);
        printf("probe list: used %u max %u\n", (unsigned)(mon.total_size - mon.free_size), (unsigned)mon.max_used);
        drag(110, 112, 110, 112, 1);
        run(300);
        lv_mem_monitor(&mon);
        printf("probe editor: used %u max %u\n", (unsigned)(mon.total_size - mon.free_size), (unsigned)mon.max_used);
        save("Notas_editor");
        static const int keys[][2] = {{44, 132}, {74, 132}, {104, 132}, {134, 132}, {44, 160}, {74, 160}};
        for (int i = 0; i < 30; ++i) {
            drag(keys[i % 6][0], keys[i % 6][1], keys[i % 6][0], keys[i % 6][1], 1);
            run(900);
            lv_mem_monitor(&mon);
            printf("probe key %d: used %u max %u\n", i, (unsigned)(mon.total_size - mon.free_size), (unsigned)mon.max_used);
        }
        save("Notas_typed");
    }
    composer_screens();
    icon_sheet();
    return 0;
}
