#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "lvgl.h"

#ifdef CHRONVS_COMPACT_C3
/* 12 registered on 20/12/2026 (SMS was the 12th and pushed Ajustes out). */
#define CHRONVS_MAX_APPS 14
#else
#define CHRONVS_MAX_APPS 10
#endif

typedef void (*chronvs_app_icon_create_cb_t)(lv_obj_t *parent);

typedef struct {
    const char *id;
    const char *name;
    chronvs_app_icon_create_cb_t create_icon;
    bool launcher_visible;
    lv_obj_t *(*create)(lv_obj_t *parent);
    void (*on_show)(void);
    void (*on_hide)(void);
    /* Delete the screen after on_hide; create() builds it again on the next
     * opening. The app must keep its timers across screens and must not
     * touch its objects while hidden. Used on the C3 to free LVGL heap. */
    bool release_on_hide;
} chronvs_app_t;

/* Creates the content layer that sits below global system UI. */
void chronvs_app_manager_init(lv_obj_t *screen);

/* Registers an app definition. IDs must be unique and remain valid forever. */
bool chronvs_app_register(const chronvs_app_t *app);

/* Lazily creates and displays an app by ID. */
bool chronvs_app_open(const char *id);

/* Shows an app temporarily at an x offset during a drag transition. */
bool chronvs_app_preview(const char *id, lv_coord_t x);
bool chronvs_app_preview_y(const char *id, lv_coord_t y);
void chronvs_app_set_active_x(lv_coord_t x);
void chronvs_app_set_active_y(lv_coord_t y);
void chronvs_app_cancel_preview(void);

/* Settle a visible active/preview app, then commit the destination or cancel
 * the preview. Other navigation cancels this owned animation first. */
bool chronvs_app_settle_y(const char *moving_id, lv_coord_t target_y,
                          const char *destination_id, uint32_t duration_ms,
                          lv_anim_path_cb_t path);
bool chronvs_app_is_settling(void);

size_t chronvs_app_count(void);
const chronvs_app_t *chronvs_app_at(size_t index);

const char *chronvs_app_active_id(void);
lv_obj_t *chronvs_app_content_layer(void);
