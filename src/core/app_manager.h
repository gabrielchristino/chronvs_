#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "lvgl.h"

/* App catalog and lifecycle: one screen per app, created on first opening
 * and shown or hidden as the user navigates. Everything here runs on the
 * LVGL task. Apps register themselves with CHRONVS_REGISTER_APP
 * (apps/app_catalog.h); see docs/apps.md. */

/* 12 registered on 20/12/2026 (SMS was the 12th and pushed Ajustes out). */
#define CHRONVS_MAX_APPS 16

/* Draws the app icon inside a plain 44 x 44 px object. */
typedef void (*chronvs_app_icon_create_cb_t)(lv_obj_t *parent);

typedef struct {
    const char *id;   /* Unique, used by chronvs_app_open(). */
    const char *name; /* Shown in the launcher. */
    chronvs_app_icon_create_cb_t create_icon;
    bool launcher_visible; /* false for watch, apps and inner screens. */
    /* Builds the screen as a child of parent; NULL on failure. */
    lv_obj_t *(*create)(lv_obj_t *parent);
    void (*on_show)(void); /* After the screen becomes visible (optional). */
    void (*on_hide)(void); /* Before another app is shown (optional). */
    /* Delete the screen after on_hide; create() builds it again on the next
     * opening. The app must keep its timers across screens and must not
     * touch its objects while hidden. Used on the C3 to free LVGL heap. */
    bool release_on_hide;
} chronvs_app_t;

/* Creates the content layer that sits below global system UI. */
void chronvs_app_manager_init(lv_obj_t *screen);

/* Registers an app definition. IDs must be unique and remain valid forever. */
bool chronvs_app_register(const chronvs_app_t *app);

/* Lazily creates and displays an app by ID, hiding the active one
 * (on_hide, then on_show of the new app). Opening the active app only
 * cancels a preview. False for an unknown ID or if create() fails. */
bool chronvs_app_open(const char *id);
/* Opens an app whose back gesture returns to back_id (the watch face for
 * its quick screens) instead of the launcher; any other open forgets it. */
bool chronvs_app_open_from(const char *id, const char *back_id);
/* Leaves the active app's first page: back where it was opened from, by
 * default the launcher ("apps"). */
void chronvs_app_back(void);

/* Drag transitions (watch <-> launcher): shows a second app at a y offset,
 * creating it if needed, without on_show/on_hide. False for an unknown ID,
 * the active app itself or a failed create(). */
bool chronvs_app_preview_y(const char *id, lv_coord_t y);
/* Moves the active app's screen while it follows a finger. */
void chronvs_app_set_active_x(lv_coord_t x);
void chronvs_app_set_active_y(lv_coord_t y);
/* Hides the preview and puts the active screen back at 0,0. */
void chronvs_app_cancel_preview(void);

/* Settle a visible active/preview app, then commit the destination or cancel
 * the preview. Other navigation cancels this owned animation first. */
bool chronvs_app_settle_y(const char *moving_id, lv_coord_t target_y,
                          const char *destination_id, uint32_t duration_ms,
                          lv_anim_path_cb_t path);
bool chronvs_app_is_settling(void);

/* Registered apps in registration order (the launcher filters them). */
size_t chronvs_app_count(void);
const chronvs_app_t *chronvs_app_at(size_t index);

/* ID of the app on screen, or NULL before the first opening. */
const char *chronvs_app_active_id(void);
/* Parent of every app screen, below the system UI layers. */
lv_obj_t *chronvs_app_content_layer(void);
