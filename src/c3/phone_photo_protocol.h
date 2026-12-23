#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Notification pictures sent by the Gadgetbridge Chronvs fork, after the
 * notify line of the same id (see docs/notification-pictures.md):
 *   GB({"t":"chronvs-img","id":ID,"w":W,"h":H,"n":BYTES})       start
 *   GB({"t":"chronvs-img","id":ID,"o":OFFSET,"d":"BASE64"})     chunk
 * The watch-face photo uses the same lines with "t":"chronvs-bg"; its id
 * (1 to 2^31-1) is the one the face's "photo" element names. */

/* Picture limits shared with the phone: a baseline JPEG as large as the
 * 240 x 240 screen, within the 24 KiB JPEG area of a flash slot. */
#define CHRONVS_PHONE_PHOTO_MAX_SIDE 240
#define CHRONVS_PHONE_PHOTO_MAX_BYTES (24 * 1024)

typedef enum {
    CHRONVS_PHOTO_LINE_NONE,  /* Not a picture line, or invalid. */
    CHRONVS_PHOTO_LINE_START,
    CHRONVS_PHOTO_LINE_CHUNK,
} chronvs_photo_line_kind_t;

typedef struct {
    int32_t id;
    bool background; /* "chronvs-bg": the watch-face photo. */
    int32_t width, height, size; /* START */
    int32_t offset;              /* CHUNK */
    const char *data, *data_end; /* CHUNK: Base64 text, quotes excluded. */
} chronvs_phone_photo_line_t;

chronvs_photo_line_kind_t chronvs_phone_photo_parse(const char *line, chronvs_phone_photo_line_t *out);

/* Streaming Base64 decoder. Skips JSON escapes ('\\' before '/'), spaces
 * and '=' padding. */
typedef struct {
    uint32_t bits;
    unsigned count;
} chronvs_base64_t;

/* Decodes from *cursor up to end, writing at most capacity bytes; advances
 * *cursor. Returns the bytes written, or -1 on a character outside Base64. */
int chronvs_base64_decode(chronvs_base64_t *state, const char **cursor, const char *end,
                          uint8_t *out, size_t capacity);
