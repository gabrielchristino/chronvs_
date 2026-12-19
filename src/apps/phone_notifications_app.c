/* Notificações: history of the phone notifications kept in RAM (compact C3).
 * The launcher-style list, detail and reply live in c3/phone_notification_ui. */
#include "apps/app_catalog.h"
#include "c3/phone_notification_ui.h"
#include "ui/Relogio_widgets.h"

static lv_obj_t *root;

static void back(void) { chronvs_app_open("apps"); }

static void show(void) { chronvs_notification_view_open(root, false, -1, back); }

static void hide(void) {
    if (chronvs_notification_view_hosted_by(root)) chronvs_notification_view_close();
}

static lv_obj_t *create(lv_obj_t *parent) {
    root = lv_obj_create(parent);
    chronvs_Relogio_surface(root);
    return root;
}

static void create_icon(lv_obj_t *parent) {
    lv_obj_t *symbol = lv_label_create(parent);
    lv_label_set_text(symbol, LV_SYMBOL_BELL);
    lv_obj_set_style_text_font(symbol, CHRONVS_FONT_24, 0);
    lv_obj_set_style_text_color(symbol, lv_color_hex(CHRONVS_UI_ACCENT), 0);
    lv_obj_center(symbol);
}

static const chronvs_app_t app = {
    .id = "notifications", .name = "Notificações", .launcher_visible = true,
    .create_icon = create_icon, .create = create, .on_show = show, .on_hide = hide,
};
CHRONVS_REGISTER_APP(app)
