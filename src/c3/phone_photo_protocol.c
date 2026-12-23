#include "c3/phone_photo_protocol.h"

#include <string.h>

#include "c3/phone_fields.h"

typedef chronvs_phone_span_t span_t;

chronvs_photo_line_kind_t chronvs_phone_photo_parse(const char *line, chronvs_phone_photo_line_t *out) {
    if (strncmp(line, "GB({", 4) != 0) return CHRONVS_PHOTO_LINE_NONE;
    span_t id = {0}, width = {0}, height = {0}, size = {0}, offset = {0}, data = {0};
    bool picture = false, background = false;
    const char *p = line + 4;
    span_t key, value;
    chronvs_phone_field_result_t field;
    while ((field = chronvs_phone_next_field(&p, &key, &value)) == CHRONVS_FIELD_NEXT) {
        if (chronvs_phone_span_equal(key, "t")) {
            background = chronvs_phone_span_equal(value, "\"chronvs-bg\"");
            if (!background && !chronvs_phone_span_equal(value, "\"chronvs-img\"")) return CHRONVS_PHOTO_LINE_NONE;
            picture = true;
        } else if (chronvs_phone_span_equal(key, "id")) id = value;
        else if (chronvs_phone_span_equal(key, "w")) width = value;
        else if (chronvs_phone_span_equal(key, "h")) height = value;
        else if (chronvs_phone_span_equal(key, "n")) size = value;
        else if (chronvs_phone_span_equal(key, "o")) offset = value;
        else if (chronvs_phone_span_equal(key, "d")) data = value;
    }
    if (!picture || field != CHRONVS_FIELD_END || strcmp(p, ")") != 0) return CHRONVS_PHOTO_LINE_NONE;
    *out = (chronvs_phone_photo_line_t){0};
    if (!chronvs_phone_read_int(id, &out->id)) return CHRONVS_PHOTO_LINE_NONE;
    out->background = background;
    if (background && out->id < 1) return CHRONVS_PHOTO_LINE_NONE;

    if (data.start) {
        const size_t length = (size_t)(data.end - data.start);
        if (length < 3 || data.start[0] != '"' || data.end[-1] != '"' ||
            !chronvs_phone_read_int(offset, &out->offset) || out->offset < 0 ||
            out->offset >= CHRONVS_PHONE_PHOTO_MAX_BYTES)
            return CHRONVS_PHOTO_LINE_NONE;
        out->data = data.start + 1;
        out->data_end = data.end - 1;
        return CHRONVS_PHOTO_LINE_CHUNK;
    }
    if (!chronvs_phone_read_int(width, &out->width) || !chronvs_phone_read_int(height, &out->height) ||
        !chronvs_phone_read_int(size, &out->size))
        return CHRONVS_PHOTO_LINE_NONE;
    if (out->width < 1 || out->width > CHRONVS_PHONE_PHOTO_MAX_SIDE ||
        out->height < 1 || out->height > CHRONVS_PHONE_PHOTO_MAX_SIDE ||
        out->size < 1 || out->size > CHRONVS_PHONE_PHOTO_MAX_BYTES)
        return CHRONVS_PHOTO_LINE_NONE;
    return CHRONVS_PHOTO_LINE_START;
}

static int base64_value(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

int chronvs_base64_decode(chronvs_base64_t *state, const char **cursor, const char *end,
                          uint8_t *out, size_t capacity) {
    size_t written = 0;
    const char *p = *cursor;
    while (p < end) {
        const char c = *p;
        if (c == '\\' || c == '=' || c == ' ' || c == '\r' || c == '\n') {
            ++p;
            continue;
        }
        const int value = base64_value(c);
        if (value < 0) {
            *cursor = p;
            return -1;
        }
        /* Each character yields at most one byte: stop before overflowing. */
        if (state->count >= 2 && written == capacity) break;
        state->bits = (state->bits << 6) | (uint32_t)value;
        state->count += 6;
        ++p;
        if (state->count >= 8) {
            state->count -= 8;
            out[written++] = (uint8_t)(state->bits >> state->count);
        }
    }
    *cursor = p;
    return (int)written;
}
