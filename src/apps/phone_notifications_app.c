/* Notificações: history of the phone notifications kept in RAM (compact C3).
 * The launcher-style list, detail and reply live in c3/phone_notification_ui. */
#include "apps/app_catalog.h"
#include "c3/phone_notification_ui.h"
#include "ui/Relogio_widgets.h"
#include "ui/icon_draw.h"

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

/* Bell: dome, flared sides and rim, with a light clapper. */
static void draw_icon(const chronvs_icon_t *icon) {
    chronvs_icon_arc(icon, 22, 19, 9, 180, 360, CHRONVS_UI_ACCENT);
    chronvs_icon_line(icon, 13, 19, 12, 30, CHRONVS_UI_ACCENT);
    chronvs_icon_line(icon, 31, 19, 32, 30, CHRONVS_UI_ACCENT);
    chronvs_icon_line(icon, 8, 31, 36, 31, CHRONVS_UI_ACCENT);
    chronvs_icon_line(icon, 22, 7, 22, 9, CHRONVS_UI_ACCENT);
    chronvs_icon_arc(icon, 22, 34, 3.5f, 0, 180, CHRONVS_UI_TEXT);
}

static void create_icon(lv_obj_t *parent) { chronvs_icon_bind(parent, draw_icon); }

static const chronvs_app_t app = {
    .id = "notifications", .name = "Notificações", .launcher_visible = true,
    .create_icon = create_icon, .create = create, .on_show = show, .on_hide = hide,
};
CHRONVS_REGISTER_APP(app)
