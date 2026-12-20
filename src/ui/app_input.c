#include "ui/app_input.h"
#include "ui/system_ui.h"
#include "ui/layout.h"
#include <stdlib.h>

static void contact_event(lv_event_t *event) {
    /* Some widgets bubble events. Handle each sample only at its target. */
    if (lv_event_get_target(event) != lv_event_get_current_target(event)) return;
    lv_event_code_t code = lv_event_get_code(event);
    if (code != LV_EVENT_PRESSED && code != LV_EVENT_PRESSING &&
        code != LV_EVENT_RELEASED) return;
    lv_indev_t *input = lv_indev_get_act();
    if (!input) return;
    chronvs_system_ui_notify_activity();
    chronvs_ui_app_input_t *state = lv_event_get_user_data(event);
    lv_point_t point; lv_indev_get_point(input, &point);
    if (code == LV_EVENT_PRESSED) {
        state->start = point;
        state->consumed = false;
    } else if (code == LV_EVENT_PRESSING && !state->consumed) {
        int dx = point.x - state->start.x;
        int dy = abs(point.y - state->start.y);
        if (state->back && dx > CHRONVS_PX(80) && dx > dy + CHRONVS_PX(20)) {
            state->consumed = true;
            lv_indev_wait_release(input);
            state->back();
        } else if (state->vertical && dy > CHRONVS_PX(80) && dy > abs(dx) + CHRONVS_PX(20)) {
            state->consumed = true;
            lv_indev_wait_release(input);
            state->vertical(point.y < state->start.y ? 1 : -1);
        }
    }
}

void chronvs_ui_app_input_bind(lv_obj_t *tree, chronvs_ui_app_input_t *state) {
    /* Non-clickable labels cannot be the target of pointer contact events.
     * Still descend: a decorative container may contain clickable controls. */
    if (lv_obj_has_flag(tree, LV_OBJ_FLAG_CLICKABLE))
        lv_obj_add_event_cb(tree, contact_event, LV_EVENT_ALL, state);
    for (unsigned i = 0; i < lv_obj_get_child_cnt(tree); ++i)
        chronvs_ui_app_input_bind(lv_obj_get_child(tree, i), state);
}

static chronvs_ui_swipe_delete_t *swipe_pending_state;

static void swipe_delete_now(void *unused) {
    (void)unused;
    chronvs_ui_swipe_delete_t *state = swipe_pending_state;
    swipe_pending_state = NULL;
    if (state && state->remove) state->remove(state->pending);
}

static void swipe_delete_event(lv_event_t *event) {
    /* Each sample only at its own target, as for the back gesture. */
    if (lv_event_get_target(event) != lv_event_get_current_target(event)) return;
    lv_indev_t *input = lv_indev_get_act();
    if (!input) return;
    chronvs_ui_swipe_delete_t *state = lv_event_get_user_data(event);
    lv_point_t point;
    lv_indev_get_point(input, &point);
    if (lv_event_get_code(event) == LV_EVENT_PRESSED) { state->start = point; return; }
    if (chronvs_system_ui_display_is_off()) return;
    for (unsigned i = 0; i < 2; ++i)
        if (state->gestures[i] && state->gestures[i]->consumed) return;
    const int dx = state->start.x - point.x, dy = abs(point.y - state->start.y);
    if (dx <= CHRONVS_PX(80) || dx <= dy + CHRONVS_PX(20)) return;
    for (unsigned i = 0; i < 2; ++i)
        if (state->gestures[i]) state->gestures[i]->consumed = true;
    lv_indev_wait_release(input);
    /* The id rides on the object that is about to be deleted: keep a copy. */
    state->pending = (intptr_t)lv_obj_get_user_data(lv_event_get_current_target(event));
    swipe_pending_state = state;
    lv_async_call(swipe_delete_now, NULL);
}

void chronvs_ui_swipe_delete_bind(lv_obj_t *obj, chronvs_ui_swipe_delete_t *state, intptr_t id) {
    lv_obj_set_user_data(obj, (void *)id);
    lv_obj_add_event_cb(obj, swipe_delete_event, LV_EVENT_PRESSED, state);
    lv_obj_add_event_cb(obj, swipe_delete_event, LV_EVENT_PRESSING, state);
}
