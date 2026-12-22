#include "c3/phone_notification_protocol.h"
#include "c3/phone_emoji_text.h"
#include "c3/phone_fields.h"

#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

typedef chronvs_phone_span_t span_t;

const char *chronvs_phone_skip_space(const char *p) {
    while (isspace((unsigned char)*p)) ++p;
    return p;
}

/* Skip values outside the supported fields, including action arrays.
 * Gadgetbridge sends data in an Espruino GB(...) wrapper. */
const char *chronvs_phone_value_end(const char *p) {
    char closes[12];
    unsigned depth = 0;
    bool string = false;
    for (; *p; ++p) {
        if (string) {
            if (*p == '\\' && p[1]) ++p;
            else if (*p == '"') string = false;
            continue;
        }
        if (!depth && (*p == ',' || *p == '}' || *p == ']')) return p;
        switch (*p) {
            case '"': string = true; break;
            case '{': case '[': case '(':
                if (depth == sizeof(closes)) return NULL;
                closes[depth++] = *p == '{' ? '}' : *p == '[' ? ']' : ')';
                break;
            case '}': case ']': case ')':
                if (!depth || closes[--depth] != *p) return NULL;
                break;
        }
    }
    return NULL;
}

bool chronvs_phone_span_equal(span_t value, const char *text) {
    const size_t length = strlen(text);
    return (size_t)(value.end - value.start) == length && !memcmp(value.start, text, length);
}

static int hex(unsigned char c) {
    if (c >= '0' && c <= '9') return c - '0';
    c |= 0x20;
    return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

static int escaped_code(const char **input, const char *end, unsigned digits) {
    if ((size_t)(end - *input) < digits) return -1;
    int code = 0;
    while (digits--) {
        int digit = hex((unsigned char)*(*input)++);
        if (digit < 0) return -1;
        code = code * 16 + digit;
    }
    return code;
}

static bool append_text(char **output, const char *limit, unsigned value, bool lines) {
    if (lines && value == '\n') {
        if (limit - *output < 1) return false;
        *(*output)++ = '\n';
        return true;
    }
    if (value < ' ' || (value >= 0x7f && value < 0xa0)) value = ' ';
    if (value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff)) value = '?';
    const unsigned width = value < 0x80 ? 1 : value < 0x800 ? 2 : value < 0x10000 ? 3 : 4;
    if ((size_t)(limit - *output) < width) return false;
    if (width == 1) {
        *(*output)++ = (char)value;
        return true;
    }
    const unsigned prefix[] = {0, 0, 0xc0, 0xe0, 0xf0};
    *(*output)++ = (char)(prefix[width] | (value >> ((width - 1) * 6)));
    for (unsigned remaining = width - 1; remaining; --remaining)
        *(*output)++ = (char)(0x80 | ((value >> ((remaining - 1) * 6)) & 0x3f));
    return true;
}

static int base64_digit(unsigned char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    return c == '/' ? 63 : -1;
}

static void read_text(span_t value, char *text, size_t capacity, bool lines) {
    const char *p = value.start;
    const char *end = value.end;
    char *out = text;
    const char *limit = text + capacity - 1;
    /* Gadgetbridge writes the UART stream in Latin-1. It sometimes uses
     * atob() for compact binary strings and escapes non-Latin-1 as Unicode. */
    if (end - p >= 8 && !strncmp(p, "atob(\"", 6) && end[-2] == '"' && end[-1] == ')') {
        uint32_t bits = 0;
        unsigned available = 0;
        for (p += 6, end -= 2; p < end && *p != '='; ++p) {
            const int digit = base64_digit((unsigned char)*p);
            if (digit < 0) break;
            bits = (bits << 6) | (unsigned)digit;
            available += 6;
            if (available >= 8) {
                available -= 8;
                if (!append_text(&out, limit, (bits >> available) & 0xff, lines)) break;
            }
        }
    } else if (end - p >= 2 && *p == '"' && end[-1] == '"') {
        for (++p, --end; p < end;) {
            int code = (unsigned char)*p++;
            if (code == '\\' && p < end) {
                switch (*p++) {
                    case 'x': code = escaped_code(&p, end, 2); break;
                    case 'u':
                        code = escaped_code(&p, end, 4);
                        if (code >= 0xd800 && code <= 0xdbff && end - p >= 6 &&
                            p[0] == '\\' && p[1] == 'u') {
                            p += 2;
                            const int low = escaped_code(&p, end, 4);
                            code = low >= 0xdc00 && low <= 0xdfff
                                ? 0x10000 + ((code - 0xd800) << 10) + (low - 0xdc00) : '?';
                        }
                        break;
                    case '"': code = '"'; break;
                    case '\\': code = '\\'; break;
                    case '/': code = '/'; break;
                    case 'n': code = lines ? '\n' : ' '; break;
                    case '2':
                        if (p < end && *p == '0') ++p;
                        code = ' ';
                        break;
                    default: code = ' '; break;
                }
            }
            if (code < 0 || !append_text(&out, limit, (unsigned)code, lines)) break;
        }
    }
    *out = '\0';
}

void chronvs_phone_read_text(span_t value, char *text, size_t capacity) { read_text(value, text, capacity, false); }

void chronvs_phone_read_lines(span_t value, char *text, size_t capacity) { read_text(value, text, capacity, true); }

bool chronvs_phone_read_int(span_t value, int32_t *out) {
    if (!value.start) return false;
    char *end;
    errno = 0;
    const long long number = strtoll(value.start, &end, 10);
    if (errno || end == value.start || end != value.end || number < INT32_MIN || number > INT32_MAX)
        return false;
    *out = (int32_t)number;
    return true;
}

chronvs_phone_field_result_t chronvs_phone_next_field(const char **cursor, span_t *key, span_t *value) {
    const char *p = chronvs_phone_skip_space(*cursor);
    if (*p == '}') {
        *cursor = p + 1;
        return CHRONVS_FIELD_END;
    }
    if (*p != '"') return CHRONVS_FIELD_INVALID;
    const char *end_key = strchr(++p, '"');
    if (!end_key) return CHRONVS_FIELD_INVALID;
    *key = (span_t){p, end_key};
    p = chronvs_phone_skip_space(end_key + 1);
    if (*p != ':') return CHRONVS_FIELD_INVALID;
    p = chronvs_phone_skip_space(p + 1);
    const char *end = chronvs_phone_value_end(p);
    if (!end || end == p || (*end != ',' && *end != '}')) return CHRONVS_FIELD_INVALID;
    *value = (span_t){p, end};
    while (value->end > p && isspace((unsigned char)value->end[-1])) --value->end;
    *cursor = *end == ',' ? end + 1 : end;
    return CHRONVS_FIELD_NEXT;
}

chronvs_notification_action_t chronvs_phone_parse_notification(
    const char *line, chronvs_phone_notification_t *message) {
    if (strncmp(line, "GB({", 4) != 0) return CHRONVS_NOTIFICATION_IGNORED;
    chronvs_notification_action_t action = CHRONVS_NOTIFICATION_IGNORED;
    span_t id = {0}, source = {0}, title = {0}, body = {0}, subject = {0}, reply = {0}, sender = {0};
    const char *p = line + 4;
    span_t key, value;
    chronvs_phone_field_result_t field;
    while ((field = chronvs_phone_next_field(&p, &key, &value)) == CHRONVS_FIELD_NEXT) {
        if (chronvs_phone_span_equal(key, "t")) {
            if (chronvs_phone_span_equal(value, "\"notify\"")) action = CHRONVS_NOTIFICATION_PUT;
            else if (chronvs_phone_span_equal(value, "\"notify-\"")) action = CHRONVS_NOTIFICATION_REMOVE;
            else if (chronvs_phone_span_equal(value, "\"notify~\"")) action = CHRONVS_NOTIFICATION_UPDATE;
            else return CHRONVS_NOTIFICATION_IGNORED;
        } else if (chronvs_phone_span_equal(key, "id")) id = value;
        else if (chronvs_phone_span_equal(key, "src")) source = value;
        else if (chronvs_phone_span_equal(key, "title")) title = value;
        else if (chronvs_phone_span_equal(key, "body")) body = value;
        else if (chronvs_phone_span_equal(key, "subject")) subject = value;
        else if (chronvs_phone_span_equal(key, "reply")) reply = value;
        else if (chronvs_phone_span_equal(key, "sender")) sender = value;
    }
    int32_t number;
    if (action == CHRONVS_NOTIFICATION_IGNORED || field != CHRONVS_FIELD_END ||
        strcmp(p, ")") != 0 || !chronvs_phone_read_int(id, &number))
        return CHRONVS_NOTIFICATION_IGNORED;
    *message = (chronvs_phone_notification_t){.id = number};
    if (source.start) chronvs_phone_read_text(source, message->source, sizeof(message->source));
    if (title.start) chronvs_phone_read_text(title, message->title, sizeof(message->title));
    if (!message->title[0] && sender.start) chronvs_phone_read_text(sender, message->title, sizeof(message->title));
    message->reply = chronvs_phone_span_equal(reply, "true") || chronvs_phone_span_equal(reply, "1");
    if (body.start) chronvs_phone_read_text(body, message->body, sizeof(message->body));
    if (!message->body[0] && subject.start) chronvs_phone_read_text(subject, message->body, sizeof(message->body));
    chronvs_phone_emoji_restore(message->title, sizeof(message->title));
    chronvs_phone_emoji_restore(message->body, sizeof(message->body));
    return action;
}
