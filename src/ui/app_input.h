#pragma once
#include "lvgl.h"

typedef struct {
    lv_point_t start;
    bool consumed;
    void (*back)(void);
    /* Optional: +1 for an upward swipe, -1 for a downward swipe. */
    void (*vertical)(int direction);
} chronvs_ui_app_input_t;

/* Bind once to each newly created subtree, after its local event handlers.
 * Set CLICKABLE flags before binding. Only clickable targets get callbacks;
 * descendants are visited even when their parent is not clickable.
 * Reports real contact activity and consumes recognized swipes before release.
 * Both axes require >80 px and >20 px dominance over the other axis.
 * The state must live as long as the app; back may delete the current page. */
void chronvs_ui_app_input_bind(lv_obj_t *tree, chronvs_ui_app_input_t *state);

/* Swipe right to left on an item to delete it: the mirror of the back
 * gesture, with the same thresholds (>80 px, >20 px dominance). On
 * recognition the contact is consumed (every non-NULL state in gestures gets
 * consumed = true, so no tap follows) and remove(id) runs from lv_async_call,
 * since it usually rebuilds the page that holds the item. Contacts already
 * consumed by one of those gestures are ignored. One state per screen; it
 * must outlive the bound objects. */
typedef struct {
    void (*remove)(intptr_t id);
    chronvs_ui_app_input_t *gestures[2];
    lv_point_t start;
    intptr_t pending;
} chronvs_ui_swipe_delete_t;

/* Bind to each deletable object (a list row, a detail page) with its id. */
void chronvs_ui_swipe_delete_bind(lv_obj_t *obj, chronvs_ui_swipe_delete_t *state, intptr_t id);
