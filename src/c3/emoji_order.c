#include "c3/emoji_order.h"

#include <stdlib.h>
#include <string.h>

#include "c3/emoji_font.h"
#include "esp_log.h"
#include "nvs.h"

static const char *TAG = "emoji_order";

/* `next` takes the uses while the grid keeps drawing `shown`. */
typedef struct {
    uint16_t shown[CHRONVS_EMOJI_COUNT], next[CHRONVS_EMOJI_COUNT];
    unsigned used;
    bool changed;
} order_t;
static order_t *order; /* NULL: closed, or no memory (the set's own order). */

/* NVS keeps code points, not positions, so a firmware with another set keeps
 * the order. 16 bits are enough: U+1Fxxx becomes 0xFxxx, a range where the
 * set has no emoji of its own. */
static uint16_t pack(uint32_t code) { return (uint16_t)code; }
static uint32_t unpack(uint16_t code) { return code >= 0xF000 ? 0x10000u + code : code; }

/* Moves index to `to`, before its current position, shifting the others. */
static void move(uint16_t *list, unsigned index, unsigned to) {
    unsigned from = to;
    while (from < CHRONVS_EMOJI_COUNT && list[from] != index) ++from;
    if (from == CHRONVS_EMOJI_COUNT) return;
    memmove(list + to + 1, list + to, (from - to) * sizeof(*list));
    list[to] = (uint16_t)index;
}

void chronvs_emoji_order_open(void) {
    chronvs_emoji_order_close();
    order = calloc(1, sizeof(*order));
    if (!order) { ESP_LOGW(TAG, "No memory for the order"); return; }
    for (unsigned i = 0; i < CHRONVS_EMOJI_COUNT; ++i) order->next[i] = (uint16_t)i;
    /* `shown` is the read buffer until the order is ready. */
    size_t size = 0;
    nvs_handle_t storage;
    if (nvs_open("chronvs_emoji", NVS_READONLY, &storage) == ESP_OK) {
        size = sizeof(order->shown);
        if (nvs_get_blob(storage, "used_v1", order->shown, &size) != ESP_OK) size = 0;
        nvs_close(storage);
    }
    for (size_t i = 0; i < size / sizeof(order->shown[0]); ++i) {
        const int index = chronvs_emoji_index(unpack(order->shown[i]));
        if (index < 0) continue; /* No longer in the set. */
        bool repeated = false;
        for (unsigned k = 0; k < order->used; ++k) repeated |= order->next[k] == index;
        if (!repeated) move(order->next, (unsigned)index, order->used++);
    }
    memcpy(order->shown, order->next, sizeof(order->shown));
}

unsigned chronvs_emoji_order_at(unsigned slot) {
    return order && slot < CHRONVS_EMOJI_COUNT ? order->shown[slot] : slot;
}

void chronvs_emoji_order_use(unsigned index) {
    if (!order || index >= CHRONVS_EMOJI_COUNT) return;
    bool known = false;
    for (unsigned i = 0; i < order->used; ++i) known |= order->next[i] == index;
    if (known && order->next[0] == index) return;
    if (!known) ++order->used;
    move(order->next, index, 0);
    order->changed = true;
}

void chronvs_emoji_order_close(void) {
    if (!order) return;
    if (order->changed) {
        /* `shown` is no longer needed: it becomes the write buffer. */
        for (unsigned i = 0; i < order->used; ++i)
            order->shown[i] = pack(chronvs_emoji_code(order->next[i]));
        nvs_handle_t storage;
        esp_err_t result = nvs_open("chronvs_emoji", NVS_READWRITE, &storage);
        if (result == ESP_OK) {
            result = nvs_set_blob(storage, "used_v1", order->shown, order->used * sizeof(order->shown[0]));
            if (result == ESP_OK) result = nvs_commit(storage);
            nvs_close(storage);
        }
        if (result != ESP_OK) ESP_LOGE(TAG, "Order not saved: %s", esp_err_to_name(result));
    }
    free(order);
    order = NULL;
}
