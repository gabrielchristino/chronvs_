/* Música and Localizar celular screens: send play/pause, track and volume,
 * or ring/stop commands through the phone command queue, keep the link open
 * while visible, and show the phone's "find watch" banner. */
#include "apps/phone_controls_app.h"

#include <string.h>

#include "apps/app_catalog.h"
#include "c3/phone_features.h"
#include "c3/phone_time.h"
#include "ui/Notas_font.h"
#include "ui/Relogio_widgets.h"
#include "ui/app_input.h"
#include "ui/system_ui.h"
#include "ui/icon_draw.h"

static lv_obj_t *track_label, *artist_label, *play_icon, *music_status, *find_status, *locator;
static lv_timer_t *refresh;
static bool showing_music, queue_failed;

static void set_label(lv_obj_t *label, const char *text) {
    if (strcmp(lv_label_get_text(label), text)) lv_label_set_text(label, text);
}

static void music_back(void) { chronvs_app_open("apps"); }
static void find_back(void) { chronvs_app_open("settings"); }

static void send(lv_event_t *event) {
    queue_failed = !chronvs_c3_phone_send((intptr_t)lv_event_get_user_data(event));
}

static void poll(lv_timer_t *timer) {
    (void)timer;
    if (chronvs_system_ui_display_is_off()) return;
    const char *status = queue_failed ? "Tente novamente" :
        chronvs_c3_phone_connected() ? "Conectado" :
        chronvs_c3_phone_time_active() ? "Conectando..." : "Celular desconectado";
    if (showing_music) {
        chronvs_phone_track_t music;
        bool playing;
        chronvs_phone_music_status(&music, &playing);
        set_label(track_label, music.track[0] ? music.track : "Sem faixa recebida");
        set_label(artist_label, music.artist);
        set_label(play_icon, playing ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
        set_label(music_status, status);
    } else set_label(find_status, status);
}

static lv_obj_t *music_button(lv_obj_t *page, const char *icon, int x, int y,
                              chronvs_phone_command_t command) {
    lv_obj_t *button = chronvs_Relogio_button(page, icon, x, y, CHRONVS_UI_CIRCLE_SIZE,
                                             CHRONVS_UI_CIRCLE_SIZE, send, command);
    lv_obj_t *label = lv_obj_get_child(button, 0);
    lv_obj_set_style_text_font(label, CHRONVS_FONT_24, 0);
    return label;
}

static lv_obj_t *page_label(lv_obj_t *parent, const char *text, const int y, const int width) {
    lv_obj_t *label = chronvs_Relogio_label(parent, text, y, &chronvs_Notas_font);
    lv_obj_set_width(label, CHRONVS_PX(width));
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    return label;
}

static lv_obj_t *create_music(lv_obj_t *parent) {
    static chronvs_ui_app_input_t input = {.back = music_back};
    lv_obj_t *root = lv_obj_create(parent);
    chronvs_Relogio_surface(root);
    lv_obj_add_flag(root, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_PRESS_LOCK);
    track_label = page_label(root, "", 93, 278);
    lv_obj_set_style_text_color(track_label, lv_color_hex(CHRONVS_UI_ACCENT), 0);
    artist_label = page_label(root, "", 127, 282);
    music_button(root, LV_SYMBOL_PREV, -84, 163, CHRONVS_PHONE_PREVIOUS);
    play_icon = music_button(root, LV_SYMBOL_PLAY, 0, 163, CHRONVS_PHONE_PLAY_PAUSE);
    music_button(root, LV_SYMBOL_NEXT, 84, 163, CHRONVS_PHONE_NEXT);
    music_button(root, LV_SYMBOL_VOLUME_MID " -", -42, 243, CHRONVS_PHONE_VOLUME_DOWN);
    music_button(root, LV_SYMBOL_VOLUME_MID " +", 42, 243, CHRONVS_PHONE_VOLUME_UP);
    music_status = page_label(root, "", 326, 260);
    chronvs_ui_app_input_bind(root, &input);
    return root;
}

static lv_obj_t *create_find(lv_obj_t *parent) {
    static chronvs_ui_app_input_t input = {.back = find_back};
    lv_obj_t *root = lv_obj_create(parent);
    chronvs_Relogio_surface(root);
    lv_obj_add_flag(root, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_PRESS_LOCK);
    page_label(root, "Localizar celular", 110, 280);
    chronvs_Relogio_action(root, "Tocar no celular", 0, 162, 201, false, send, CHRONVS_PHONE_RING);
    chronvs_Relogio_action(root, "Parar toque", 0, 234, 201, true, send, CHRONVS_PHONE_STOP_RING);
    find_status = page_label(root, "", 307, 270);
    chronvs_ui_app_input_bind(root, &input);
    return root;
}

static void show(bool music) {
    showing_music = music;
    queue_failed = false;
    chronvs_c3_phone_controls_set_visible(true);
    if (!refresh) refresh = lv_timer_create(poll, 200, NULL);
    lv_timer_resume(refresh);
    poll(NULL);
}

static void show_music(void) { show(true); }
static void show_find(void) { show(false); }

static void hide(void) {
    chronvs_c3_phone_controls_set_visible(false);
    lv_timer_pause(refresh);
}

/* Two beamed notes. */
static void draw_icon(const chronvs_icon_t *icon) {
    chronvs_icon_line(icon, 17, 31, 17, 13, CHRONVS_UI_ACCENT);
    chronvs_icon_line(icon, 33, 28, 33, 10, CHRONVS_UI_ACCENT);
    chronvs_icon_bar(icon, 17, 12, 33, 9, CHRONVS_PX(6), CHRONVS_UI_ACCENT);
    chronvs_icon_dot(icon, 13.5f, 31, 4.5f, CHRONVS_UI_ACCENT);
    chronvs_icon_dot(icon, 29.5f, 28, 4.5f, CHRONVS_UI_ACCENT);
}

static void icon(lv_obj_t *parent) { chronvs_icon_bind(parent, draw_icon); }

void chronvs_phone_locator_poll(void) {
    if (chronvs_system_ui_display_is_off()) return;
    const bool visible = chronvs_phone_find_requested();
    if (visible && !locator) {
        locator = lv_label_create(lv_layer_top());
        lv_label_set_text(locator, "Localizando Tempus");
        lv_obj_set_style_text_font(locator, &chronvs_Notas_font, 0);
        lv_obj_set_style_text_color(locator, lv_color_hex(CHRONVS_UI_ACCENT), 0);
        lv_obj_set_style_bg_color(locator, lv_color_hex(CHRONVS_UI_PANEL), 0);
        lv_obj_set_style_bg_opa(locator, LV_OPA_COVER, 0);
        lv_obj_set_style_pad_all(locator, CHRONVS_PX(10), 0);
        lv_obj_align(locator, LV_ALIGN_TOP_MID, 0, CHRONVS_PX(50));
    } else if (!visible && locator) {
        lv_obj_del(locator);
        locator = NULL;
    }
}

static const chronvs_app_t music_app = {
    .id = "music", .name = "Música", .launcher_visible = true,
    .create = create_music, .create_icon = icon, .on_show = show_music, .on_hide = hide,
    .release_on_hide = true, /* Its labels are only used while it is shown. */
};
static const chronvs_app_t find_app = {
    .id = "find_phone", .name = "Localizar celular", .launcher_visible = false,
    .create = create_find, .on_show = show_find, .on_hide = hide,
};
CHRONVS_REGISTER_APP(music_app)
CHRONVS_REGISTER_APP(find_app)
