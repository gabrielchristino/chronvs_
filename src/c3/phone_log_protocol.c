#include "c3/phone_log_protocol.h"

#include <stdio.h>
#include <string.h>

#include "c3/phone_fields.h"

bool chronvs_phone_hello_parse(const char *line, chronvs_phone_hello_t *out) {
    if (strncmp(line, "GB({", 4) != 0) return false;
    chronvs_phone_hello_t hello = {0};
    bool matched = false;
    const char *p = line + 4;
    chronvs_phone_span_t key, value;
    chronvs_phone_field_result_t field;
    while ((field = chronvs_phone_next_field(&p, &key, &value)) == CHRONVS_FIELD_NEXT) {
        if (chronvs_phone_span_equal(key, "t")) {
            if (!chronvs_phone_span_equal(value, "\"chronvs\"")) return false;
            matched = true;
        } else if (chronvs_phone_span_equal(key, "v")) {
            chronvs_phone_read_int(value, &hello.version);
        } else if (chronvs_phone_span_equal(key, "log")) {
            int32_t flag = 0;
            hello.log = chronvs_phone_read_int(value, &flag) ? flag != 0
                                                             : chronvs_phone_span_equal(value, "true");
        }
    }
    if (field != CHRONVS_FIELD_END || !matched) return false;
    *out = hello;
    return true;
}

/* Bytes the escaped form of c needs. */
static size_t escaped_size(unsigned char c) {
    if (c == '"' || c == '\\' || c == '\n' || c == '\r' || c == '\t') return 2;
    return c < 0x20 ? 6 : 1;
}

static size_t put_escaped(char *out, unsigned char c) {
    switch (c) {
        case '"': memcpy(out, "\\\"", 2); return 2;
        case '\\': memcpy(out, "\\\\", 2); return 2;
        case '\n': memcpy(out, "\\n", 2); return 2;
        case '\r': memcpy(out, "\\r", 2); return 2;
        case '\t': memcpy(out, "\\t", 2); return 2;
        default:
            if (c < 0x20) {
                snprintf(out, 7, "\\u%04x", c);
                return 6;
            }
            *out = (char)c;
            return 1;
    }
}

size_t chronvs_phone_log_format(char *out, size_t capacity, uint32_t position, uint32_t lost,
                                const char *text, size_t length, size_t *used) {
    *used = 0;
    static const char tail[] = "\"}\r\n";
    int header = lost
        ? snprintf(out, capacity, "{\"t\":\"chronvs-log\",\"p\":%lu,\"lost\":%lu,\"msg\":\"",
                   (unsigned long)position, (unsigned long)lost)
        : snprintf(out, capacity, "{\"t\":\"chronvs-log\",\"p\":%lu,\"msg\":\"", (unsigned long)position);
    if (header < 0 || (size_t)header + sizeof(tail) > capacity) return 0;
    const size_t limit = capacity - sizeof(tail); /* Room for the tail and its NUL. */
    size_t at = (size_t)header, taken = 0, line_start_at = at;
    bool complete = true;
    for (size_t i = 0; i < length; ++i) {
        const unsigned char c = (unsigned char)text[i];
        if (at + escaped_size(c) > limit) {
            /* Keep whole lines; cut only a single line that never fits. */
            if (taken) at = line_start_at;
            else taken = i;
            complete = false;
            break;
        }
        at += put_escaped(out + at, c);
        if (c == '\n') {
            taken = i + 1;
            line_start_at = at;
        }
    }
    /* No line break at all: the text is one unfinished line, sent whole. */
    if (!taken && complete) taken = length;
    else if (complete && taken < length) at = line_start_at; /* Leave the unfinished piece out. */
    if (!taken) return 0;
    memcpy(out + at, tail, sizeof(tail));
    *used = taken;
    return at + sizeof(tail) - 1;
}
