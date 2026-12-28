#pragma once
/* One blob in RAM, so the order survives closing the panel in the test. */
#include <string.h>
#include "esp_err.h"
typedef uint32_t nvs_handle_t;
typedef enum { NVS_READONLY, NVS_READWRITE } nvs_open_mode_t;
extern unsigned char nvs_blob[2048];
extern size_t nvs_blob_size;
extern unsigned nvs_writes;
static inline esp_err_t nvs_open(const char *n, nvs_open_mode_t m, nvs_handle_t *h) { (void)n; (void)m; *h = 1; return ESP_OK; }
static inline void nvs_close(nvs_handle_t h) { (void)h; }
static inline esp_err_t nvs_commit(nvs_handle_t h) { (void)h; return ESP_OK; }
static inline esp_err_t nvs_get_blob(nvs_handle_t h, const char *k, void *v, size_t *s) {
    (void)h; (void)k;
    if (!nvs_blob_size || nvs_blob_size > *s) return ESP_ERR_NVS_NOT_FOUND;
    memcpy(v, nvs_blob, *s = nvs_blob_size);
    return ESP_OK;
}
static inline esp_err_t nvs_set_blob(nvs_handle_t h, const char *k, const void *v, size_t s) {
    (void)h; (void)k;
    memcpy(nvs_blob, v, nvs_blob_size = s);
    ++nvs_writes;
    return ESP_OK;
}
