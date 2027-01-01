/* GC9A01 display over SPI at 80 MHz and CST816D touch over I2C. LVGL draws
 * into one 60-row DMA strip; flush() waits for the DMA interrupt before
 * lv_disp_flush_ready(). The panel itself rotates the image 90 degrees
 * (swap_xy), and read_pointer() rotates the touch to match. Pins and
 * measurements: docs/esp32-2424s012c.md. */
#include <string.h>

#include "c3/phone_shot.h"
#include "c3/board.h"
#include "c3/touch_palm.h"
#include "core/app_manager.h"
#include "ui/layout.h"
#include "ui/system_ui.h"

#include "driver/gpio.h"
#include "driver/i2c.h"
#include "driver/ledc.h"
#include "driver/spi_master.h"
#include "esp_attr.h"
#include "esp_lcd_gc9a01.h"
#include "esp_lcd_panel_commands.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lvgl.h"

enum {
    LCD_SCLK = 6, LCD_MOSI = 7, LCD_DC = 2, LCD_CS = 10, LCD_BL = 3,
    TOUCH_SDA = 4, TOUCH_SCL = 5, TOUCH_IRQ = 0, TOUCH_RST = 1,
    BOOT = 9, CST816_ADDRESS = 0x15, CST816_GESTURE = 0x01, CST816_ID = 0xA7,
    CST816_IRQ_CONTROL = 0xFA, CST816_IRQ_TOUCH = 1 << 6, CST816_IRQ_CHANGE = 1 << 5,
};

static const char *TAG = "chronvs_c3";
static esp_lcd_panel_handle_t panel;
static esp_lcd_panel_io_handle_t panel_io;
static SemaphoreHandle_t transfer_done;
enum { STRIP_ROWS = 60 };
_Static_assert(LV_COLOR_DEPTH == 16 && LV_COLOR_16_SWAP == 1,
               "The GC9A01 port expects wire-order RGB565");
static DMA_ATTR lv_color_t panel_pixels[CHRONVS_SCREEN_SIZE * STRIP_ROWS];
static lv_disp_draw_buf_t draw_buffer;
static lv_disp_drv_t display;
static lv_indev_drv_t touch;
static lv_indev_t *touch_device;
static volatile bool touch_pending;
static bool touch_ready;
static bool panel_asleep;
static int64_t panel_changed_us; /* Last sleep in or sleep out command. */

static bool transfer_complete(esp_lcd_panel_io_handle_t io,
                              esp_lcd_panel_io_event_data_t *event, void *arg) {
    (void)io;
    (void)event;
    (void)arg;
    BaseType_t wake = pdFALSE;
    xSemaphoreGiveFromISR(transfer_done, &wake);
    /* ESP-IDF 5.3.1's esp_lcd SPI backend discards the callback result.
     * Wake the task after the interrupt instead of waiting for the next tick. */
    if (wake) portYIELD_FROM_ISR();
    return wake == pdTRUE;
}

static void flush(lv_disp_drv_t *driver, const lv_area_t *area, lv_color_t *data) {
    static bool first_frame_sent;
    chronvs_phone_shot_tap(area, data);
    esp_err_t err = esp_lcd_panel_draw_bitmap(panel, area->x1, area->y1,
                                             area->x2 + 1, area->y2 + 1, data);
    if (err == ESP_OK) {
        xSemaphoreTake(transfer_done, portMAX_DELAY);
        if (!first_frame_sent && lv_disp_flush_is_last(driver)) {
            first_frame_sent = true;
            ESP_LOGI(TAG, "LVGL first frame transferred to GC9A01");
        }
    } else ESP_LOGE(TAG, "GC9A01 transfer: %s", esp_err_to_name(err));
    lv_disp_flush_ready(driver);
}

static void init_display(void) {
    gpio_set_level(LCD_BL, 0);
    gpio_set_direction(LCD_BL, GPIO_MODE_OUTPUT);
    gpio_hold_dis(LCD_BL);
    gpio_deep_sleep_hold_dis();
    const ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE, .duty_resolution = LEDC_TIMER_10_BIT,
        .timer_num = LEDC_TIMER_0, .freq_hz = 5000, .clk_cfg = LEDC_AUTO_CLK,
    };
    const ledc_channel_config_t backlight = {
        .gpio_num = LCD_BL, .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0, .timer_sel = LEDC_TIMER_0,
    };
    ESP_ERROR_CHECK(ledc_timer_config(&timer));
    ESP_ERROR_CHECK(ledc_channel_config(&backlight));
    const spi_bus_config_t spi = {
        .sclk_io_num = LCD_SCLK, .mosi_io_num = LCD_MOSI, .miso_io_num = -1,
        .quadwp_io_num = -1, .quadhd_io_num = -1,
        .max_transfer_sz = sizeof(panel_pixels),
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &spi, SPI_DMA_CH_AUTO));
    transfer_done = xSemaphoreCreateBinary();
    ESP_ERROR_CHECK(transfer_done ? ESP_OK : ESP_ERR_NO_MEM);
    const esp_lcd_panel_io_spi_config_t bus_config = {
        .cs_gpio_num = LCD_CS, .dc_gpio_num = LCD_DC, .pclk_hz = 80 * 1000 * 1000,
        .lcd_cmd_bits = 8, .lcd_param_bits = 8, .trans_queue_depth = 1,
        .on_color_trans_done = transfer_complete,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi(SPI2_HOST, &bus_config, &panel_io));
    const esp_lcd_panel_dev_config_t config = {
        .reset_gpio_num = -1, .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_BGR,
        .bits_per_pixel = 16,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_gc9a01(panel_io, &config, &panel));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(panel));
    ESP_ERROR_CHECK(esp_lcd_panel_init(panel));
    /* Interface turned 90 degrees clockwise on the wrist (20/12/2026). It was
     * mirror_x only, which kept the CST816 axes; mirror_x composed with the
     * clockwise turn is a plain transpose. read_pointer() turns the touch. */
    ESP_ERROR_CHECK(esp_lcd_panel_swap_xy(panel, true));
    ESP_ERROR_CHECK(esp_lcd_panel_mirror(panel, false, false));
    ESP_ERROR_CHECK(esp_lcd_panel_invert_color(panel, true));
    for (int y = 0; y < CHRONVS_SCREEN_SIZE; y += STRIP_ROWS) {
        ESP_ERROR_CHECK(esp_lcd_panel_draw_bitmap(panel, 0, y, CHRONVS_SCREEN_SIZE,
            LV_MIN(y + STRIP_ROWS, CHRONVS_SCREEN_SIZE), panel_pixels));
        xSemaphoreTake(transfer_done, portMAX_DELAY);
    }
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(panel, true));
    panel_changed_us = esp_timer_get_time();
}

static esp_err_t touch_read(uint8_t reg, uint8_t *data, size_t size) {
    return i2c_master_write_read_device(I2C_NUM_0, CST816_ADDRESS, &reg, 1,
                                        data, size, 2);
}

static void touch_interrupt(void *arg) {
    (void)arg;
    touch_pending = true;
}

static void init_touch(void) {
    const i2c_config_t bus = {
        .mode = I2C_MODE_MASTER, .sda_io_num = TOUCH_SDA, .scl_io_num = TOUCH_SCL,
        .sda_pullup_en = GPIO_PULLUP_ENABLE, .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = 400000,
    };
    ESP_ERROR_CHECK(i2c_param_config(I2C_NUM_0, &bus));
    ESP_ERROR_CHECK(i2c_driver_install(I2C_NUM_0, I2C_MODE_MASTER, 0, 0, 0));
    gpio_set_direction(TOUCH_RST, GPIO_MODE_OUTPUT);
    gpio_set_level(TOUCH_RST, 0);
    gpio_hold_dis(TOUCH_RST);
    vTaskDelay(pdMS_TO_TICKS(20));
    gpio_set_level(TOUCH_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(100));
    gpio_set_direction(TOUCH_IRQ, GPIO_MODE_INPUT);
    gpio_set_pull_mode(TOUCH_IRQ, GPIO_PULLUP_ONLY);
    gpio_set_intr_type(TOUCH_IRQ, GPIO_INTR_NEGEDGE);
    ESP_ERROR_CHECK(gpio_install_isr_service(0));
    ESP_ERROR_CHECK(gpio_isr_handler_add(TOUCH_IRQ, touch_interrupt, NULL));
    gpio_set_direction(BOOT, GPIO_MODE_INPUT);
    gpio_set_pull_mode(BOOT, GPIO_PULLUP_ONLY);

    uint8_t id;
    touch_ready = touch_read(CST816_ID, &id, 1) == ESP_OK;
    if (touch_ready) {
        ESP_LOGI(TAG, "CST816 at 0x15, chip ID 0x%02x", (unsigned)id);
        /* Request coordinate reports during a drag and an interrupt on lift. */
        const uint8_t irq_config[] = {CST816_IRQ_CONTROL, CST816_IRQ_TOUCH | CST816_IRQ_CHANGE};
        const esp_err_t result = i2c_master_write_to_device(I2C_NUM_0, CST816_ADDRESS,
                                                           irq_config, sizeof(irq_config), 2);
        if (result != ESP_OK) ESP_LOGW(TAG, "CST816 IRQ configuration: %s", esp_err_to_name(result));
    } else {
        ESP_LOGW(TAG, "CST816 did not answer the boot probe; waiting for touch");
    }
}


static void read_pointer(lv_indev_drv_t *driver, lv_indev_data_t *data) {
    (void)driver;
    static lv_point_t point;
    static bool pressed, wake_contact, off_contact;
    static TickType_t last_valid;
    static chronvs_touch_off_t touch_off;
    if (touch_pending || pressed || !gpio_get_level(TOUCH_IRQ)) {
        touch_pending = false;
        /* gesture, fingers, x high (event in bits 6-7), x low, y high, y low */
        uint8_t raw[6];
        if (touch_read(CST816_GESTURE, raw, sizeof(raw)) == ESP_OK) {
            const uint8_t *packet = raw + 1;
            const unsigned x = ((packet[1] & 0x0f) << 8) | packet[2];
            const unsigned y = ((packet[3] & 0x0f) << 8) | packet[4];
            pressed = packet[0] != 0 && (packet[1] >> 6) != 1 &&
                      x < CHRONVS_SCREEN_SIZE && y < CHRONVS_SCREEN_SIZE;
            /* On the watch face, holding the glass 3 s (a finger or a palm) or
             * a double tap turns the display off; the rest of a held contact
             * is ignored, so it neither clicks nor wakes it again. */
            const chronvs_touch_gesture_t gesture = chronvs_touch_off_update(
                &touch_off, packet[0] != 0, pressed, x, y, pdTICKS_TO_MS(xTaskGetTickCount()));
            const char *active = chronvs_app_active_id();
            if (gesture != CHRONVS_TOUCH_NONE && active && !strcmp(active, "watch") &&
                chronvs_system_ui_display_is_active()) {
                if (gesture == CHRONVS_TOUCH_HOLD) off_contact = true;
                lv_indev_reset(touch_device, NULL);
                chronvs_system_ui_display_sleep();
                ESP_LOGI(TAG, "%s on the watch face: display off",
                         gesture == CHRONVS_TOUCH_HOLD ? "Hold" : "Double tap");
            }
            /* CST816 axes match the old orientation; undo the clockwise turn. */
            if (pressed) point = (lv_point_t){y, CHRONVS_SCREEN_SIZE - 1 - x};
            last_valid = xTaskGetTickCount();
            if (!touch_ready) {
                ESP_LOGI(TAG, "CST816 responding to touch");
                touch_ready = true;
            }
        } else if (xTaskGetTickCount() - last_valid >= pdMS_TO_TICKS(100)) {
            pressed = false;
            /* No release packet: end the contact here, so the next one starts fresh. */
            chronvs_touch_off_update(&touch_off, false, false, 0, 0, pdTICKS_TO_MS(xTaskGetTickCount()));
        }
    }
    if (!pressed) wake_contact = off_contact = false;
    else if (!off_contact && !chronvs_system_ui_display_is_active()) {
        wake_contact = true;
        chronvs_touch_off_disarm(&touch_off); /* The waking tap is not a first tap. */
        chronvs_system_ui_notify_activity();
    }
    data->point = point;
    data->state = pressed && !wake_contact && !off_contact ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

void chronvs_c3_board_init(void) {
    ESP_LOGI(TAG, "Starting Chronvs on GC9A01 240x240");
    init_display();
    init_touch();
    lv_init();
    lv_disp_draw_buf_init(&draw_buffer, panel_pixels, NULL,
                          CHRONVS_SCREEN_SIZE * STRIP_ROWS);
    lv_disp_drv_init(&display);
    display.hor_res = CHRONVS_SCREEN_SIZE;
    display.ver_res = CHRONVS_SCREEN_SIZE;
    display.flush_cb = flush;
    display.draw_buf = &draw_buffer;
    lv_disp_t *lcd = lv_disp_drv_register(&display);
    ESP_ERROR_CHECK(lcd ? ESP_OK : ESP_ERR_NO_MEM);
    lv_disp_set_theme(lcd, lv_theme_default_init(lcd, lv_color_hex(0xf2b84b),
                                               lv_color_hex(0x55634F), true, LV_FONT_DEFAULT));
    lv_indev_drv_init(&touch);
    touch.type = LV_INDEV_TYPE_POINTER;
    touch.scroll_limit = CHRONVS_PX(LV_INDEV_DEF_SCROLL_LIMIT);
    touch.gesture_limit = CHRONVS_PX(LV_INDEV_DEF_GESTURE_LIMIT);
    touch.gesture_min_velocity = CHRONVS_PX(LV_INDEV_DEF_GESTURE_MIN_VELOCITY);
    touch.read_cb = read_pointer;
    touch_device = lv_indev_drv_register(&touch);
    ESP_ERROR_CHECK(touch_device ? ESP_OK : ESP_ERR_NO_MEM);
}

/* The GC9A01 keeps scanning with the backlight off; its sleep mode stops the
 * scan and the booster and keeps the image memory. The controller needs
 * 120 ms between opposite sleep commands and 5 ms after leaving sleep. */
static void panel_sleep(bool asleep) {
    if (asleep == panel_asleep) return;
    const int64_t since_ms = (esp_timer_get_time() - panel_changed_us) / 1000;
    if (since_ms < 120) vTaskDelay(pdMS_TO_TICKS(120 - since_ms) + 1);
    if (asleep) ESP_ERROR_CHECK_WITHOUT_ABORT(esp_lcd_panel_disp_on_off(panel, false));
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_lcd_panel_io_tx_param(
        panel_io, asleep ? LCD_CMD_SLPIN : LCD_CMD_SLPOUT, NULL, 0));
    panel_asleep = asleep;
    panel_changed_us = esp_timer_get_time();
    if (!asleep) vTaskDelay(pdMS_TO_TICKS(10) + 1);
}

void chronvs_c3_backlight(unsigned percent) {
    static bool suspended;
    const bool off = percent == 0;
    if (suspended != off) {
        suspended = off;
        lv_disp_enable_invalidation(NULL, !off);
        if (off) lv_timer_pause(_lv_disp_get_refr_timer(NULL));
        else {
            panel_sleep(false);
            lv_obj_invalidate(lv_scr_act());
            lv_refr_now(NULL);
            ESP_ERROR_CHECK_WITHOUT_ABORT(esp_lcd_panel_disp_on_off(panel, true));
        }
    }
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, percent * 1023 / 100);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
    if (off) panel_sleep(true); /* After the light, so the change is not seen. */
}

/* Floating, the backlight gate, the touch reset and the panel's inputs drift
 * during every nap with the display off, tens of times a second. */
void chronvs_c3_board_keep_pins(void) {
    static const uint8_t pins[] = {LCD_SCLK, LCD_MOSI, LCD_DC, LCD_CS, LCD_BL,
                                   TOUCH_SDA, TOUCH_SCL, TOUCH_IRQ, TOUCH_RST, BOOT};
    for (size_t i = 0; i < sizeof(pins) / sizeof(pins[0]); ++i)
        ESP_ERROR_CHECK_WITHOUT_ABORT(gpio_sleep_sel_dis(pins[i]));
}

bool chronvs_c3_boot_pressed(void) {
    return !gpio_get_level(BOOT);
}

bool chronvs_c3_board_timer_wake(void) {
    return esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER;
}

/* seconds 0: only a touch wakes the watch. */
static void __attribute__((noreturn)) deep_sleep(uint32_t seconds) {
    /* The lateral switch drives the IP5306, so the touch IRQ is the wake
     * signal while the board remains powered. Keep the touch out of reset. */
    ESP_ERROR_CHECK(esp_deep_sleep_enable_gpio_wakeup(
        1ULL << TOUCH_IRQ, ESP_GPIO_WAKEUP_GPIO_LOW));
    ESP_ERROR_CHECK(gpio_hold_en(TOUCH_RST));
    chronvs_c3_backlight(0);
    ledc_stop(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 0);
    gpio_hold_en(LCD_BL);
    gpio_deep_sleep_hold_en();
    panel_sleep(true); /* Usually already asleep with the backlight. */
    /* Let the panel settle and the last touch IRQ return high before sleeping. */
    vTaskDelay(pdMS_TO_TICKS(120));
    /* Only now, with no wait left before the sleep: automatic light sleep uses
     * the same wake timer, so any wait here leaves it armed for about 0.1 s. */
    if (seconds) ESP_ERROR_CHECK(esp_sleep_enable_timer_wakeup((uint64_t)seconds * 1000000ULL));
    else esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_TIMER); /* Logs an error if it was never armed. */
    esp_deep_sleep_start();
}

void chronvs_c3_board_sleep_for(uint32_t seconds) { deep_sleep(seconds); }
void chronvs_c3_board_power_off(void) { deep_sleep(0); }
