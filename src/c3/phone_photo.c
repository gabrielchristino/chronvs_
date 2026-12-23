/* Notification pictures: flash slots, ROM TJpgDec decoding, mapped drawing.
 * See docs/notification-pictures.md. */
#include "c3/phone_photo.h"

#include <stdatomic.h>
#include <stdlib.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "rom/tjpgd.h"
#include "services/phone_notifications.h"

static const char *TAG = "chronvs_photo";

enum {
    SECTOR = 4096,
    /* Slot layout: JPEG first (erased sector by sector while it arrives),
     * then the RGB565 pixels, erased by the decoder. */
    JPEG_AREA = CHRONVS_PHONE_PHOTO_MAX_BYTES,
    PIXEL_AREA = CHRONVS_PHONE_PHOTO_MAX_SIDE * CHRONVS_PHONE_PHOTO_MAX_SIDE * 2,
    SLOT_BYTES = JPEG_AREA + (PIXEL_AREA + SECTOR - 1) / SECTOR * SECTOR, /* 140 KiB */
    SLOT_LIMIT = CHRONVS_PHONE_NOTIFICATION_LIMIT,
    /* The watch-face photo keeps the last slot, with this header after its
     * pixels so it survives a reboot (the notification slots do not). */
    BG_MAGIC = 0x43484247, /* "CHBG" */
    BG_HEADER = JPEG_AREA + PIXEL_AREA,
    /* TJpgDec work area: 3100 bytes is the documented minimum for the ROM
     * build (512-byte input buffer, Huffman and IDCT tables). */
    POOL_BYTES = 3200,
    WORKER_STACK = 3072,
    /* A MCU is at most 16 pixels wide at scale 0. */
    ROW_PIXELS = 16,
};

typedef enum { SLOT_FREE, SLOT_RECEIVING, SLOT_DECODING, SLOT_READY } slot_state_t;
typedef struct {
    int32_t id;
    uint16_t width, height;
    uint32_t sequence; /* Decode order: the oldest READY slot is reused first. */
    uint8_t state;
} slot_t;

static slot_t slots[SLOT_LIMIT + 1];
static unsigned slot_count; /* Notification slots; the background slot follows them. */
static int bg_slot = -1;
static uint32_t bg_ready_id; /* Id of the decoded background photo, 0 when none. */
static esp_partition_mmap_handle_t bg_handle;
static const void *bg_pixels;
static uint32_t bg_mapped_id;
typedef struct { uint32_t magic, id; uint16_t width, height; } bg_header_t;
static const esp_partition_t *partition;
static bool unavailable;
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static int mapped = -1;
static esp_partition_mmap_handle_t map_handle;
static uint32_t sequence;
static atomic_uint revision;
static QueueHandle_t queue;
static atomic_bool worker_running;

/* Receiver state: NimBLE host task only. */
static int rx_slot = -1;
static int32_t rx_id;
static uint32_t rx_size, rx_next;
static unsigned rx_erased; /* JPEG sectors already erased. */
static chronvs_base64_t rx_base64;

static uint32_t slot_base(int slot) { return (uint32_t)slot * SLOT_BYTES; }

static bool storage_ready(void) {
    if (partition) return true;
    if (unavailable) return false;
    unavailable = true;
    const esp_partition_t *found = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
                                                            ESP_PARTITION_SUBTYPE_ANY, "photos");
    if (!found) {
        ESP_LOGW(TAG, "No \"photos\" partition: notification pictures disabled");
        return false;
    }
    unsigned count = found->size / SLOT_BYTES;
    if (count > SLOT_LIMIT + 1) count = SLOT_LIMIT + 1;
    if (count >= 2) bg_slot = (int)--count;
    queue = count ? xQueueCreate(SLOT_LIMIT, sizeof(uint8_t)) : NULL;
    if (!queue) {
        ESP_LOGW(TAG, "Pictures disabled (%u slots, queue %s)", count, queue ? "ok" : "failed");
        return false;
    }
    slot_count = count;
    unavailable = false;
    partition = found;
    if (bg_slot >= 0) {
        bg_header_t header;
        if (esp_partition_read(partition, slot_base(bg_slot) + BG_HEADER, &header, sizeof(header)) == ESP_OK &&
            header.magic == BG_MAGIC && header.width == CHRONVS_PHONE_PHOTO_MAX_SIDE &&
            header.height == CHRONVS_PHONE_PHOTO_MAX_SIDE) {
            slots[bg_slot] = (slot_t){.id = (int32_t)header.id, .width = header.width,
                                      .height = header.height, .state = SLOT_READY};
            bg_ready_id = header.id;
        }
    }
    ESP_LOGI(TAG, "%u picture slots of %u KiB%s%s", slot_count, (unsigned)(SLOT_BYTES / 1024),
             bg_slot >= 0 ? ", one for the watch-face photo" : "", bg_ready_id ? " (kept)" : "");
    return true;
}

static void set_state(int slot, slot_state_t state) {
    taskENTER_CRITICAL(&lock);
    slots[slot].state = state;
    taskEXIT_CRITICAL(&lock);
}

/* ---- Decoder task ------------------------------------------------------ */

typedef struct {
    uint32_t base, position, size;
    uint16_t width;
    bool failed;
} job_t;

static UINT jpeg_input(JDEC *decoder, BYTE *buffer, UINT bytes) {
    job_t *job = decoder->device;
    if (bytes > job->size - job->position) bytes = job->size - job->position;
    if (buffer && bytes &&
        esp_partition_read(partition, job->base + job->position, buffer, bytes) != ESP_OK) {
        job->failed = true;
        return 0;
    }
    job->position += bytes;
    return bytes;
}

static UINT jpeg_output(JDEC *decoder, void *bitmap, JRECT *rect) {
    job_t *job = decoder->device;
    const unsigned width = rect->right - rect->left + 1u;
    if (width > ROW_PIXELS) {
        job->failed = true;
        return 0;
    }
    const BYTE *rgb = bitmap;
    uint8_t row[ROW_PIXELS * 2];
    for (unsigned y = rect->top; y <= rect->bottom; ++y) {
        for (unsigned x = 0; x < width; ++x, rgb += 3) {
            const uint16_t pixel = (uint16_t)((rgb[0] & 0xf8) << 8 | (rgb[1] & 0xfc) << 3 | rgb[2] >> 3);
            row[x * 2] = (uint8_t)(pixel >> 8); /* LV_COLOR_16_SWAP: high byte first. */
            row[x * 2 + 1] = (uint8_t)pixel;
        }
        const uint32_t at = job->base + JPEG_AREA + ((uint32_t)y * job->width + rect->left) * 2u;
        if (esp_partition_write(partition, at, row, width * 2u) != ESP_OK) {
            job->failed = true;
            return 0;
        }
    }
    return 1;
}

static void decode(int slot, void *pool) {
    const int64_t started_us = esp_timer_get_time();
    taskENTER_CRITICAL(&lock);
    const slot_t info = slots[slot];
    taskEXIT_CRITICAL(&lock);
    job_t job = {.base = slot_base(slot), .size = JPEG_AREA, .width = info.width};
    /* The JPEG length is not kept: TJpgDec stops at its end marker. */
    bool ok = pool && esp_partition_erase_range(partition, job.base + JPEG_AREA, SLOT_BYTES - JPEG_AREA) == ESP_OK;
    JDEC decoder;
    JRESULT result = JDR_PAR;
    if (ok) {
        result = jd_prepare(&decoder, jpeg_input, pool, POOL_BYTES, &job);
        ok = result == JDR_OK && decoder.width == info.width && decoder.height == info.height;
    }
    if (ok) {
        result = jd_decomp(&decoder, jpeg_output, 0);
        ok = result == JDR_OK && !job.failed;
    }
    if (ok && slot == bg_slot) {
        const bg_header_t header = {.magic = BG_MAGIC, .id = (uint32_t)info.id, .width = info.width,
                                    .height = info.height};
        ok = esp_partition_write(partition, job.base + BG_HEADER, &header, sizeof(header)) == ESP_OK;
    }
    taskENTER_CRITICAL(&lock);
    slots[slot].state = ok ? SLOT_READY : SLOT_FREE;
    if (ok) slots[slot].sequence = ++sequence;
    if (slot == bg_slot) bg_ready_id = ok ? (uint32_t)info.id : 0;
    taskEXIT_CRITICAL(&lock);
    if (ok) {
        atomic_fetch_add(&revision, 1);
        ESP_LOGI(TAG, "Picture %ld ready: %ux%u in %lld ms", (long)info.id, info.width, info.height,
                 (esp_timer_get_time() - started_us) / 1000);
    } else {
        ESP_LOGW(TAG, "Picture %ld not decoded (TJpgDec %d, %ux%u expected%s)", (long)info.id, (int)result,
                 info.width, info.height, pool ? "" : ", no memory");
    }
}

static void worker(void *arg) {
    (void)arg;
    for (;;) {
        void *pool = heap_caps_malloc(POOL_BYTES, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        uint8_t slot;
        while (xQueueReceive(queue, &slot, 0) == pdTRUE) decode(slot, pool);
        free(pool);
        atomic_store(&worker_running, false);
        /* A picture queued after the last receive would wait for the next one. */
        if (!uxQueueMessagesWaiting(queue) || atomic_exchange(&worker_running, true)) break;
    }
    vTaskDelete(NULL);
}

/* ---- Receiver ---------------------------------------------------------- */

static void rx_abort(const char *reason) {
    if (rx_slot < 0) return;
    ESP_LOGW(TAG, "Picture %ld dropped at %lu/%lu bytes: %s", (long)rx_id, (unsigned long)rx_next,
             (unsigned long)rx_size, reason);
    /* The background JPEG area changed, but its pixels and header did not. */
    set_state(rx_slot, rx_slot == bg_slot && bg_ready_id ? SLOT_READY : SLOT_FREE);
    if (rx_slot == bg_slot && bg_ready_id) {
        taskENTER_CRITICAL(&lock);
        slots[bg_slot].id = (int32_t)bg_ready_id;
        taskEXIT_CRITICAL(&lock);
    }
    rx_slot = -1;
}

/* Same id first (a resent picture), then a free slot, then the oldest
 * picture; never the mapped one or one in use. */
static int claim_slot(int32_t id, uint16_t width, uint16_t height) {
    int chosen = -1;
    taskENTER_CRITICAL(&lock);
    for (unsigned i = 0; i < slot_count && chosen < 0; ++i)
        if (slots[i].id == id && (int)i != mapped &&
            (slots[i].state == SLOT_READY || slots[i].state == SLOT_FREE)) chosen = (int)i;
    for (unsigned i = 0; i < slot_count && chosen < 0; ++i)
        if (slots[i].state == SLOT_FREE) chosen = (int)i;
    if (chosen < 0)
        for (unsigned i = 0; i < slot_count; ++i)
            if (slots[i].state == SLOT_READY && (int)i != mapped &&
                (chosen < 0 || slots[i].sequence < slots[chosen].sequence)) chosen = (int)i;
    if (chosen >= 0) slots[chosen] = (slot_t){.id = id, .width = width, .height = height, .state = SLOT_RECEIVING};
    taskEXIT_CRITICAL(&lock);
    return chosen;
}

static void rx_start(const chronvs_phone_photo_line_t *line) {
    rx_abort("replaced by a new picture");
    if (!storage_ready()) return;
    int slot = -1;
    if (line->background) {
        if (bg_slot < 0 || line->width != CHRONVS_PHONE_PHOTO_MAX_SIDE ||
            line->height != CHRONVS_PHONE_PHOTO_MAX_SIDE) {
            ESP_LOGW(TAG, "Watch-face photo dropped: %ldx%ld, %s", (long)line->width, (long)line->height,
                     bg_slot < 0 ? "no slot" : "240x240 expected");
            return;
        }
        /* The face keeps showing the old photo until the new one is decoded. */
        taskENTER_CRITICAL(&lock);
        slots[bg_slot] = (slot_t){.id = line->id, .width = (uint16_t)line->width,
                                  .height = (uint16_t)line->height, .state = SLOT_RECEIVING};
        taskEXIT_CRITICAL(&lock);
        slot = bg_slot;
    } else {
        slot = claim_slot(line->id, (uint16_t)line->width, (uint16_t)line->height);
    }
    if (slot < 0) {
        ESP_LOGW(TAG, "Picture %ld dropped: every slot is in use", (long)line->id);
        return;
    }
    rx_slot = slot;
    rx_id = line->id;
    rx_size = (uint32_t)line->size;
    rx_next = 0;
    rx_erased = 0;
    rx_base64 = (chronvs_base64_t){0};
    ESP_LOGD(TAG, "Picture %ld: %ldx%ld, %ld bytes into slot %d", (long)rx_id, (long)line->width,
             (long)line->height, (long)line->size, slot);
}

static void rx_finish(void) {
    const int slot = rx_slot;
    rx_slot = -1;
    set_state(slot, SLOT_DECODING);
    const uint8_t index = (uint8_t)slot;
    if (xQueueSend(queue, &index, 0) != pdTRUE) {
        ESP_LOGW(TAG, "Picture %ld dropped: decode queue full", (long)rx_id);
        set_state(slot, SLOT_FREE);
        return;
    }
    if (!atomic_exchange(&worker_running, true) &&
        xTaskCreate(worker, "photo_jpeg", WORKER_STACK, NULL, 2, NULL) != pdPASS) {
        atomic_store(&worker_running, false);
        xQueueReset(queue);
        set_state(slot, SLOT_FREE);
        ESP_LOGW(TAG, "Picture %ld dropped: no memory for the decoder task", (long)rx_id);
    }
}

static void rx_chunk(const chronvs_phone_photo_line_t *line) {
    if (rx_slot < 0 || line->id != rx_id) return;
    if ((uint32_t)line->offset != rx_next) {
        rx_abort("chunk out of order");
        return;
    }
    const uint32_t base = slot_base(rx_slot);
    const char *cursor = line->data;
    uint8_t buffer[192];
    while (cursor < line->data_end) {
        const int bytes = chronvs_base64_decode(&rx_base64, &cursor, line->data_end, buffer, sizeof(buffer));
        if (bytes < 0) { rx_abort("invalid Base64"); return; }
        if (!bytes) break;
        const uint32_t end = rx_next + (uint32_t)bytes;
        if (end > rx_size) { rx_abort("more data than announced"); return; }
        for (; rx_erased * SECTOR < end; ++rx_erased)
            if (esp_partition_erase_range(partition, base + rx_erased * SECTOR, SECTOR) != ESP_OK) {
                rx_abort("flash erase failed");
                return;
            }
        if (esp_partition_write(partition, base + rx_next, buffer, (size_t)bytes) != ESP_OK) {
            rx_abort("flash write failed");
            return;
        }
        rx_next = end;
    }
    if (rx_next == rx_size) rx_finish();
}

void chronvs_phone_photo_receive(chronvs_photo_line_kind_t kind, const chronvs_phone_photo_line_t *line) {
    if (kind == CHRONVS_PHOTO_LINE_START) rx_start(line);
    else if (kind == CHRONVS_PHOTO_LINE_CHUNK) rx_chunk(line);
}

bool chronvs_phone_photo_receiving(void) { return rx_slot >= 0; }

/* ---- Main task ---------------------------------------------------------- */

uint32_t chronvs_phone_photo_revision(void) { return atomic_load(&revision); }

void chronvs_phone_photo_unmap(void) {
    if (mapped < 0) return;
    esp_partition_munmap(map_handle);
    taskENTER_CRITICAL(&lock);
    mapped = -1;
    taskEXIT_CRITICAL(&lock);
}

const void *chronvs_phone_photo_map(int32_t id, uint16_t *width, uint16_t *height) {
    chronvs_phone_photo_unmap();
    if (!partition) return NULL;
    int slot = -1;
    taskENTER_CRITICAL(&lock);
    for (unsigned i = 0; i < slot_count && slot < 0; ++i)
        if (slots[i].state == SLOT_READY && slots[i].id == id) slot = (int)i;
    if (slot >= 0) {
        mapped = slot;
        *width = slots[slot].width;
        *height = slots[slot].height;
    }
    taskEXIT_CRITICAL(&lock);
    if (slot < 0) return NULL;
    const void *pixels = NULL;
    const esp_err_t error = esp_partition_mmap(partition, slot_base(slot) + JPEG_AREA,
                                               (size_t)*width * *height * 2u, ESP_PARTITION_MMAP_DATA,
                                               &pixels, &map_handle);
    if (error != ESP_OK) {
        ESP_LOGW(TAG, "Picture %ld not mapped: %s", (long)id, esp_err_to_name(error));
        taskENTER_CRITICAL(&lock);
        mapped = -1;
        taskEXIT_CRITICAL(&lock);
        return NULL;
    }
    return pixels;
}

void chronvs_phone_photo_forget(int32_t id) {
    taskENTER_CRITICAL(&lock);
    for (unsigned i = 0; i < slot_count; ++i)
        if (slots[i].state == SLOT_READY && slots[i].id == id && (int)i != mapped) slots[i].state = SLOT_FREE;
    taskEXIT_CRITICAL(&lock);
}

/* ---- Watch-face photo (main task) --------------------------------------- */

const void *chronvs_phone_photo_background(uint32_t id) {
    if (!id || !storage_ready() || bg_slot < 0) return NULL;
    taskENTER_CRITICAL(&lock);
    const bool ready = bg_ready_id == id && slots[bg_slot].state != SLOT_DECODING;
    taskEXIT_CRITICAL(&lock);
    if (!ready) {
        /* Being decoded, or another photo: let the old mapping go. */
        if (bg_pixels) {
            esp_partition_munmap(bg_handle);
            bg_pixels = NULL;
            bg_mapped_id = 0;
        }
        return NULL;
    }
    if (bg_pixels && bg_mapped_id == id) return bg_pixels;
    if (bg_pixels) esp_partition_munmap(bg_handle);
    bg_pixels = NULL;
    const void *pixels = NULL;
    const esp_err_t error = esp_partition_mmap(partition, slot_base(bg_slot) + JPEG_AREA, PIXEL_AREA,
                                               ESP_PARTITION_MMAP_DATA, &pixels, &bg_handle);
    if (error != ESP_OK) {
        ESP_LOGW(TAG, "Watch-face photo not mapped: %s", esp_err_to_name(error));
        return NULL;
    }
    bg_pixels = pixels;
    bg_mapped_id = id;
    return bg_pixels;
}
