#include "c3/phone_sync_protocol.h"

#include <stdio.h>
#include <string.h>

#include "c3/phone_fields.h"
#include "services/watch_face_spec.h"

typedef chronvs_phone_span_t span_t;

/* Walks the top-level fields; type is the "t" value. */
static bool fields(const char *line, span_t *type, const char *const *names, span_t *values, unsigned count) {
    if (strncmp(line, "GB({", 4) != 0) return false;
    const char *p = line + 4;
    span_t key, value;
    chronvs_phone_field_result_t field;
    *type = (span_t){0};
    while ((field = chronvs_phone_next_field(&p, &key, &value)) == CHRONVS_FIELD_NEXT) {
        if (chronvs_phone_span_equal(key, "t")) *type = value;
        for (unsigned i = 0; i < count; ++i)
            if (chronvs_phone_span_equal(key, names[i])) values[i] = value;
    }
    return field == CHRONVS_FIELD_END && type->start;
}

chronvs_sync_line_kind_t chronvs_phone_sync_kind(const char *line) {
    /* Cheap filter first: every sync line starts with a chronvs- type. */
    if (strncmp(line, "GB({", 4) != 0 || !strstr(line, "\"chronvs-")) return CHRONVS_SYNC_LINE_NONE;
    span_t type;
    if (!fields(line, &type, NULL, NULL, 0)) return CHRONVS_SYNC_LINE_NONE;
    if (chronvs_phone_span_equal(type, "\"chronvs-contacts\"")) return CHRONVS_SYNC_LINE_CONTACTS;
    if (chronvs_phone_span_equal(type, "\"chronvs-cfg\"")) return CHRONVS_SYNC_LINE_CONFIG;
    if (chronvs_phone_span_equal(type, "\"chronvs-note-get\"")) return CHRONVS_SYNC_LINE_NOTE_GET;
    if (chronvs_phone_span_equal(type, "\"chronvs-note\"")) return CHRONVS_SYNC_LINE_NOTE_PUT;
    if (chronvs_phone_span_equal(type, "\"chronvs-shot\"")) return CHRONVS_SYNC_LINE_SHOT;
    if (chronvs_phone_span_equal(type, "\"chronvs-face\"")) return CHRONVS_SYNC_LINE_FACE;
    return CHRONVS_SYNC_LINE_NONE;
}

static bool parse_contact(const char **cursor, chronvs_phone_contact_t *contact) {
    const char *p = *cursor;
    if (*p++ != '{') return false;
    span_t key, value, name = {0}, phone = {0};
    chronvs_phone_field_result_t field;
    while ((field = chronvs_phone_next_field(&p, &key, &value)) == CHRONVS_FIELD_NEXT) {
        if (chronvs_phone_span_equal(key, "n")) name = value;
        else if (chronvs_phone_span_equal(key, "p")) phone = value;
    }
    if (field != CHRONVS_FIELD_END || !name.start || !phone.start) return false;
    memset(contact, 0, sizeof(*contact));
    chronvs_phone_read_text(name, contact->name, sizeof(contact->name));
    char number[48];
    chronvs_phone_read_text(phone, number, sizeof(number));
    size_t kept = 0;
    for (const char *c = number; *c && kept + 1 < sizeof(contact->phone); ++c) {
        if (*c >= '0' && *c <= '9') contact->phone[kept++] = *c;
        else if (*c == '+' && !kept) contact->phone[kept++] = '+';
    }
    *cursor = chronvs_phone_skip_space(p);
    return contact->name[0] && kept;
}

bool chronvs_phone_sync_parse_contacts(const char *line, chronvs_phone_contact_t *out, unsigned *count) {
    static const char *const names[] = {"c"};
    span_t type, list = {0};
    if (!fields(line, &type, names, &list, 1) || !chronvs_phone_span_equal(type, "\"chronvs-contacts\"") ||
        !list.start || *list.start != '[') return false;
    const char *p = chronvs_phone_skip_space(list.start + 1);
    *count = 0;
    while (*p == '{') {
        chronvs_phone_contact_t contact;
        if (!parse_contact(&p, &contact)) return false;
        if (*count < CHRONVS_PHONE_CONTACT_LIMIT) out[(*count)++] = contact;
        if (*p != ',') break;
        p = chronvs_phone_skip_space(p + 1);
    }
    return *p == ']';
}

bool chronvs_phone_sync_parse_config(const char *line, chronvs_sync_config_t *out) {
    static const char *const names[] = {"light", "power", "sleep", "sleep_from", "sleep_to", "link"};
    span_t type, values[6] = {0};
    if (!fields(line, &type, names, values, 6) || !chronvs_phone_span_equal(type, "\"chronvs-cfg\"")) return false;
    int32_t numbers[6] = {-1, -1, -1, -1, -1, -1};
    for (unsigned i = 0; i < 6; ++i)
        if (values[i].start && !chronvs_phone_read_int(values[i], &numbers[i])) return false;
    const int32_t light = numbers[0], power = numbers[1], sleep = numbers[2];
    if (light != -1 && light != 0 && light != 10 && light != 35 && light != 50 && light != 75 && light != 100) return false;
    if (power < -1 || power > 3 || sleep < -1 || sleep > 1) return false;
    if (numbers[3] < -1 || numbers[3] > 1439 || numbers[4] < -1 || numbers[4] > 1439) return false;
    if (numbers[5] < -1 || numbers[5] > 2) return false;
    *out = (chronvs_sync_config_t){(int8_t)light, (int8_t)power, (int8_t)sleep,
                                   (int16_t)numbers[3], (int16_t)numbers[4], (int8_t)numbers[5]};
    return true;
}

bool chronvs_phone_sync_parse_face(const char *line, char *name, size_t name_capacity,
                                   uint32_t *background, char *spec, size_t spec_capacity) {
    static const char *const names[] = {"name", "bg", "els"};
    span_t type, values[3] = {0};
    if (!fields(line, &type, names, values, 3) || !chronvs_phone_span_equal(type, "\"chronvs-face\"") ||
        !values[2].start)
        return false;
    char color[8] = "000000";
    if (values[1].start) chronvs_phone_read_text(values[1], color, sizeof(color));
    if (!chronvs_face_parse_color(color, background)) return false;
    name[0] = '\0';
    if (values[0].start) chronvs_phone_read_text(values[0], name, name_capacity);
    chronvs_phone_read_text(values[2], spec, spec_capacity);
    return true;
}

bool chronvs_phone_sync_parse_note(const char *line, unsigned *slot, char *text, size_t capacity) {
    static const char *const names[] = {"slot", "text"};
    span_t type, values[2] = {0};
    if (!fields(line, &type, names, values, 2)) return false;
    const bool put = chronvs_phone_span_equal(type, "\"chronvs-note\"");
    if (!put && !chronvs_phone_span_equal(type, "\"chronvs-note-get\"")) return false;
    int32_t number;
    if (!values[0].start || !chronvs_phone_read_int(values[0], &number) || number < 0 || number >= Notas_NOTE_LIMIT)
        return false;
    *slot = (unsigned)number;
    if (!put || !text) return true;
    if (!values[1].start) return false;
    chronvs_phone_read_lines(values[1], text, capacity);
    return true;
}

size_t chronvs_phone_sync_notes_text(char *out, size_t capacity, const uint32_t *revisions) {
    int used = snprintf(out, capacity, "{\"t\":\"chronvs-notes\",\"rev\":[");
    for (unsigned i = 0; used > 0 && (size_t)used < capacity && i < Notas_NOTE_LIMIT; ++i)
        used += snprintf(out + used, capacity - (size_t)used, "%s%lu", i ? "," : "", (unsigned long)revisions[i]);
    if (used > 0 && (size_t)used < capacity) used += snprintf(out + used, capacity - (size_t)used, "]}\r\n");
    return used > 0 && (size_t)used < capacity ? (size_t)used : 0;
}

size_t chronvs_phone_shot_row(uint8_t *out, size_t capacity, unsigned x, unsigned y,
                              const uint8_t *pixels, unsigned count) {
    if (capacity < 3 || x > 255 || y > 255 || !count || count > 255) return 0;
    size_t used = 3;
    unsigned runs = 0;
    for (unsigned i = 0; i < count;) {
        unsigned run = 1;
        while (i + run < count && pixels[2 * (i + run)] == pixels[2 * i] &&
               pixels[2 * (i + run) + 1] == pixels[2 * i + 1]) ++run;
        if (used + 3 > capacity) return 0;
        out[used++] = (uint8_t)run;
        out[used++] = pixels[2 * i];
        out[used++] = pixels[2 * i + 1];
        ++runs;
        i += run;
    }
    out[0] = (uint8_t)y;
    out[1] = (uint8_t)x;
    out[2] = (uint8_t)runs;
    return used;
}

size_t chronvs_phone_shot_line(char *out, size_t capacity, unsigned seq, const uint8_t *data, size_t length) {
    static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    int used = snprintf(out, capacity, "{\"t\":\"chronvs-shot\",\"i\":%u,\"d\":\"", seq);
    if (used < 0 || (size_t)used + (length + 2) / 3 * 4 + 5 > capacity) return 0;
    char *p = out + used;
    for (size_t i = 0; i < length; i += 3) {
        const uint32_t bits = (uint32_t)data[i] << 16 | (i + 1 < length ? (uint32_t)data[i + 1] << 8 : 0) |
                              (i + 2 < length ? data[i + 2] : 0);
        *p++ = digits[bits >> 18 & 63];
        *p++ = digits[bits >> 12 & 63];
        *p++ = i + 1 < length ? digits[bits >> 6 & 63] : '=';
        *p++ = i + 2 < length ? digits[bits & 63] : '=';
    }
    memcpy(p, "\"}\r\n", 5);
    return (size_t)(p - out) + 4;
}
