idf_component_register(
    SRCS c3/main.c c3/board.c c3/power_menu.c c3/settings_app.c c3/time.c c3/sleep_plan.c c3/touch_palm.c c3/sleep_schedule.c
         c3/phone_time.c c3/phone_protocol.c c3/phone_notification_protocol.c
         c3/phone_features.c c3/phone_features_protocol.c c3/phone_call.c c3/phone_outbox.c c3/ota_ui.c
         c3/phone_notification_ui.c c3/text_composer.c c3/emoji_font.c c3/emoji_order.c
         c3/phone_emoji_text.c c3/phone_photo.c c3/phone_photo_protocol.c
         c3/phone_log.c c3/phone_log_protocol.c c3/phone_ota.c c3/phone_ota_protocol.c
         c3/phone_sync.c c3/phone_sync_protocol.c c3/phone_shot.c
         platform/panel_autotest.c
         apps/app_catalog.c apps/watch_app.c apps/app_list_app.c
         apps/Relogio_app.c apps/Relogio_pages.c apps/Calendario_app.c apps/phone_notifications_app.c
         apps/phone_controls_app.c apps/sms_app.c apps/camera_app.c apps/navigation_app.c
         apps/Calendario_reminders.c apps/Calendario_phone.c apps/Notas_app.c apps/calculator_app.c apps/weather_app.c
         core/app_manager.c core/calendar.c core/calculator.c core/Notas_text.c
         services/Relogio_service.c services/Notas_service.c
         services/weather_service.c services/weather_data.c services/phone_notifications.c
         services/phone_calendar.c services/phone_contacts.c
         services/watch_face.c services/watch_face_spec.c
         ui/app_input.c ui/control_style.c ui/Notas_font.c ui/system_ui.c
         ui/Relogio_alert.c ui/Relogio_widgets.c ui/weather_icon.c ui/arc_list.c ui/icon_draw.c ui/top_clock.c ui/time_picker.c ui/face_font.c ui/face_font_80.c
    INCLUDE_DIRS "."
    PRIV_REQUIRES driver esp_lcd esp_timer nvs_flash esp_partition app_update esp_app_format
                  bt
                  lvgl__lvgl espressif__esp_lcd_gc9a01)
