/* Câmera: remote shutter for the phone. Opening the app asks the Gadgetbridge
 * Chronvs fork to open its camera screen, the big circle takes a photo and
 * leaving closes it. The link stays open while the app is visible; the phone
 * reports each step (chronvs-cam), shown below the shutter. */
#include <stdio.h>
#include <string.h>

#include "apps/app_catalog.h"
#include "c3/phone_features.h"
#include "c3/phone_time.h"
#include "ui/Notas_font.h"
#include "ui/Relogio_widgets.h"
#include "ui/app_input.h"
#include "ui/control_style.h"
#include "ui/system_ui.h"

static lv_obj_t *status;
static lv_timer_t *refresh;
static bool queue_failed;

static void back(void) { chronvs_app_open("apps"); }
static chronvs_ui_app_input_t input = {.back = back};

static void shoot(lv_event_t *event) {
    (void)event;
    if (input.consumed) return;
    queue_failed = !chronvs_c3_phone_send(CHRONVS_PHONE_CAMERA_SHOOT);
}

static void poll(lv_timer_t *timer) {
    (void)timer;
    if (chronvs_system_ui_display_is_off()) return;
    unsigned shots;
    const chronvs_camera_state_t state = chronvs_phone_camera_state(&shots);
    char text[40];
    if (queue_failed) snprintf(text, sizeof(text), "Tente novamente");
    else if (!chronvs_c3_phone_connected()) snprintf(text, sizeof(text), "Conectando...");
    else if (state == CHRONVS_CAMERA_ERROR) snprintf(text, sizeof(text), "A câmera não abriu");
    else if (shots == 1) snprintf(text, sizeof(text), "1 foto tirada");
    else if (shots) snprintf(text, sizeof(text), "%u fotos tiradas", shots);
    else if (state == CHRONVS_CAMERA_OPEN) snprintf(text, sizeof(text), "Câmera aberta");
    else snprintf(text, sizeof(text), "Abrindo a câmera...");
    if (strcmp(lv_label_get_text(status), text)) lv_label_set_text(status, text);
}

static lv_obj_t *create(lv_obj_t *parent) {
    lv_obj_t *root = lv_obj_create(parent);
    chronvs_Relogio_surface(root);
    lv_obj_add_flag(root, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_PRESS_LOCK);
    /* Shutter: a large accent ring, like a camera button. */
    lv_obj_t *shutter = lv_btn_create(root);
    lv_obj_remove_style_all(shutter);
    lv_obj_set_size(shutter, CHRONVS_PX(150), CHRONVS_PX(150));
    lv_obj_align(shutter, LV_ALIGN_CENTER, 0, CHRONVS_PX(-14));
    lv_obj_set_style_radius(shutter, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(shutter, lv_color_hex(CHRONVS_UI_SURFACE), 0);
    lv_obj_set_style_bg_color(shutter, lv_color_hex(CHRONVS_UI_ACCENT), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(shutter, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(shutter, lv_color_hex(CHRONVS_UI_ACCENT), 0);
    lv_obj_set_style_border_width(shutter, CHRONVS_PX(10), 0);
    lv_obj_add_flag(shutter, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_event_cb(shutter, shoot, LV_EVENT_CLICKED, NULL);
    status = chronvs_Relogio_text(root, "", 312, 280, &chronvs_Notas_font, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_color(status, lv_color_hex(CHRONVS_UI_TEXT_DIM), 0);
    chronvs_ui_app_input_bind(root, &input);
    return root;
}

static void show(void) {
    queue_failed = false;
    chronvs_phone_camera_reset();
    chronvs_c3_phone_controls_set_visible(true);
    chronvs_c3_phone_send(CHRONVS_PHONE_CAMERA_OPEN);
    if (!refresh) refresh = lv_timer_create(poll, 200, NULL);
    lv_timer_resume(refresh);
    poll(NULL);
}

static void hide(void) {
    chronvs_c3_phone_send(CHRONVS_PHONE_CAMERA_CLOSE);
    chronvs_c3_phone_controls_set_visible(false);
    lv_timer_pause(refresh);
}

/* Camera body with a lens: a wide rounded box, a bump on top and a ring. */
static void icon(lv_obj_t *parent) {
    lv_obj_t *body = lv_obj_create(parent);
    lv_obj_remove_style_all(body);
    lv_obj_set_size(body, CHRONVS_PX(40), CHRONVS_PX(28));
    lv_obj_align(body, LV_ALIGN_CENTER, 0, CHRONVS_PX(3));
    lv_obj_set_style_radius(body, CHRONVS_PX(6), 0);
    lv_obj_set_style_bg_color(body, lv_color_hex(CHRONVS_UI_ACCENT), 0);
    lv_obj_set_style_bg_opa(body, LV_OPA_COVER, 0);
    lv_obj_t *bump = lv_obj_create(parent);
    lv_obj_remove_style_all(bump);
    lv_obj_set_size(bump, CHRONVS_PX(14), CHRONVS_PX(8));
    lv_obj_align(bump, LV_ALIGN_CENTER, CHRONVS_PX(-6), CHRONVS_PX(-14));
    lv_obj_set_style_radius(bump, CHRONVS_PX(2), 0);
    lv_obj_set_style_bg_color(bump, lv_color_hex(CHRONVS_UI_ACCENT), 0);
    lv_obj_set_style_bg_opa(bump, LV_OPA_COVER, 0);
    lv_obj_t *lens = lv_obj_create(body);
    lv_obj_remove_style_all(lens);
    lv_obj_set_size(lens, CHRONVS_PX(16), CHRONVS_PX(16));
    lv_obj_center(lens);
    lv_obj_set_style_radius(lens, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(lens, lv_color_hex(CHRONVS_UI_PANEL), 0);
    lv_obj_set_style_bg_opa(lens, LV_OPA_COVER, 0);
    lv_obj_clear_flag(body, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(bump, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(lens, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
}

static const chronvs_app_t camera_app = {
    .id = "camera", .name = "Câmera", .launcher_visible = true,
    .create = create, .create_icon = icon, .on_show = show, .on_hide = hide,
    .release_on_hide = true,
};
CHRONVS_REGISTER_APP(camera_app)
