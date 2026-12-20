#include "apps/app_catalog.h"

#include <stddef.h>

#include "core/app_manager.h"
#include "esp_log.h"

static const chronvs_app_t *discovered_apps[CHRONVS_MAX_APPS];
static size_t discovered_count, dropped_count;

void chronvs_apps_add(const chronvs_app_t *app) {
    if (app == NULL) return;
    if (discovered_count < sizeof(discovered_apps) / sizeof(discovered_apps[0]))
        discovered_apps[discovered_count++] = app;
    else ++dropped_count; /* Constructors run before logging; reported below. */
}

bool chronvs_apps_register_all(void) {
    if (dropped_count)
        ESP_LOGE("app_catalog", "%u app(s) dropped: raise CHRONVS_MAX_APPS (%u)",
                 (unsigned)dropped_count, (unsigned)CHRONVS_MAX_APPS);
    for (size_t index = 0; index < discovered_count; ++index) {
        if (!chronvs_app_register(discovered_apps[index])) return false;
    }
    return true;
}
