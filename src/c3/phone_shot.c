#include "c3/phone_shot.h"

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "c3/phone_sync_protocol.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "ui/system_ui.h"

static const char *TAG = "chronvs_shot";
enum { BLOCK = 2048, BLOCKS = 16, LINE_BYTES = 384, LINES_PER_TURN = 6 };
enum { IDLE, CAPTURING, READY, FAILED };

static atomic_bool requested;
static atomic_int state = IDLE;
static uint8_t *blocks[BLOCKS];
static size_t length;  /* Written by the main task while CAPTURING. */
static bool overflow;
static size_t sent;    /* Bluetooth task, while READY. */
static unsigned seq;

void chronvs_phone_shot_request(void) { requested = true; }

static void release(void) {
    for (unsigned i = 0; i < BLOCKS; ++i) {
        free(blocks[i]);
        blocks[i] = NULL;
    }
    length = sent = 0;
    seq = 0;
}

static void append(const uint8_t *data, size_t size) {
    for (size_t i = 0; i < size && !overflow; ++i) {
        const size_t block = length / BLOCK;
        if (block >= BLOCKS) {
            overflow = true;
            return;
        }
        if (!blocks[block] && !(blocks[block] = heap_caps_malloc(BLOCK, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT))) {
            overflow = true;
            return;
        }
        blocks[block][length % BLOCK] = data[i];
        ++length;
    }
}

void chronvs_phone_shot_tap(const lv_area_t *area, const lv_color_t *data) {
    if (atomic_load(&state) != CAPTURING || overflow) return;
    const unsigned width = (unsigned)lv_area_get_width(area);
    static uint8_t row[3 + 3 * 240]; /* Main task stack is 3.5 KB: keep it off. */
    for (int y = area->y1; y <= area->y2 && !overflow; ++y) {
        const size_t size = chronvs_phone_shot_row(row, sizeof(row), (unsigned)area->x1, (unsigned)y,
            (const uint8_t *)(data + (size_t)(y - area->y1) * width), width);
        if (!size) overflow = true;
        else append(row, size);
    }
}

void chronvs_phone_shot_poll(void) {
    if (!atomic_exchange(&requested, false)) return;
    if (atomic_load(&state) != IDLE) return; /* One at a time. */
    if (chronvs_system_ui_display_is_off()) {
        state = FAILED;
        return;
    }
    overflow = false;
    length = 0;
    state = CAPTURING;
    lv_obj_invalidate(lv_scr_act());
    lv_obj_invalidate(lv_layer_top());
    lv_refr_now(NULL);
    ESP_LOGI(TAG, "Screenshot %s (%u bytes)", overflow ? "too large" : "taken", (unsigned)length);
    if (overflow) release();
    state = overflow ? FAILED : READY;
}

/* Reads LINE_BYTES of the capture from offset. */
static size_t copy_out(uint8_t *out, size_t offset) {
    size_t size = 0;
    while (size < LINE_BYTES && offset + size < length) {
        out[size] = blocks[(offset + size) / BLOCK][(offset + size) % BLOCK];
        ++size;
    }
    return size;
}

bool chronvs_phone_shot_send(uint16_t connection, chronvs_phone_shot_write_t write) {
    const int now = atomic_load(&state);
    if (now == FAILED) {
        if (!write(connection, "{\"t\":\"chronvs-shot\",\"err\":1}\r\n")) return false;
        state = IDLE;
        return true;
    }
    if (now != READY) return true;
    static uint8_t data[LINE_BYTES]; /* Session task only; its stack is 4 KB. */
    static char line[LINE_BYTES / 3 * 4 + 64];
    for (unsigned i = 0; i < LINES_PER_TURN && sent < length; ++i) {
        const size_t size = copy_out(data, sent);
        if (!chronvs_phone_shot_line(line, sizeof(line), seq, data, size) || !write(connection, line))
            return false;
        sent += size;
        ++seq;
    }
    if (sent < length) return true;
    snprintf(line, sizeof(line), "{\"t\":\"chronvs-shot\",\"end\":%u}\r\n", (unsigned)length);
    if (!write(connection, line)) return false;
    release();
    state = IDLE;
    return true;
}
