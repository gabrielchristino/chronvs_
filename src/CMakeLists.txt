# This file was automatically generated for projects
# without default 'CMakeLists.txt' file.

if(IDF_TARGET STREQUAL "esp32c3")
    idf_component_register(
        SRCS c3/main.c c3/board.c c3/power_menu.c c3/settings_app.c c3/time.c
             c3/phone_time.c c3/phone_protocol.c c3/phone_notification_protocol.c
             c3/phone_features.c c3/phone_features_protocol.c c3/phone_call.c c3/phone_outbox.c
             c3/phone_notification_ui.c c3/text_composer.c c3/emoji_font.c
             c3/phone_emoji_text.c
             platform/panel_autotest.c
             apps/app_catalog.c apps/watch_app.c apps/app_list_app.c
             apps/Relogio_app.c apps/Relogio_pages.c apps/Calendario_app.c apps/phone_notifications_app.c
             apps/phone_controls_app.c apps/sms_app.c
             apps/Calendario_reminders.c apps/Calendario_phone.c apps/Notas_app.c apps/calculator_app.c apps/weather_app.c
             core/app_manager.c core/calendar.c core/calculator.c core/Notas_text.c
             services/Relogio_service.c services/Notas_service.c services/wifi_session_service.c
             services/weather_service.c services/weather_data.c services/phone_notifications.c
             services/phone_calendar.c services/phone_contacts.c
             ui/app_input.c ui/control_style.c ui/Notas_font.c ui/system_ui.c
             ui/Relogio_alert.c ui/Relogio_widgets.c ui/weather_icon.c ui/arc_list.c
        INCLUDE_DIRS "."
        PRIV_REQUIRES driver esp_lcd esp_timer esp_wifi esp_event esp_netif lwip nvs_flash
                      esp_http_client mbedtls bt
                      lvgl__lvgl espressif__esp_lcd_gc9a01)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE CHRONVS_COMPACT_C3)
    return()
endif()

file(GLOB_RECURSE app_sources ${CMAKE_SOURCE_DIR}/src/*.*)
list(FILTER app_sources EXCLUDE REGEX "/c3/|/idf_component\\.yml$")

list(FILTER app_sources EXCLUDE REGEX "/phone_(notifications|controls_app|calendar|contacts)|/Calendario_phone|/sms_app")
set(chronvs_requires espressif__esp-sr)
if(CHRONVS_TAILTINY)
    list(APPEND chronvs_requires tailtiny)
endif()
idf_component_register(SRCS ${app_sources} REQUIRES ${chronvs_requires})
