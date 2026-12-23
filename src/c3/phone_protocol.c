#include "c3/phone_protocol.h"
#include "c3/phone_time.h"

#include <stdio.h>
#include <stdint.h>
#include <string.h>

bool chronvs_phone_parse_time(const char *line, int64_t *seconds) {
    static const char prefix[] = "setTime(";
    if (strncmp(line, prefix, sizeof(prefix) - 1) != 0) return false;
    const char *p = line + sizeof(prefix) - 1;
    int64_t value = 0;
    while (*p >= '0' && *p <= '9') {
        value = value * 10 + (*p++ - '0');
        if (value >= 4102444800LL) return false; /* 2100-01-01 UTC. */
    }
    if (value < 946684800LL || p[0] != ')' || p[1] != ';') return false;
    /* Gadgetbridge follows setTime with Espruino settings commands. The
     * Chronvs keeps its configured time zone and only uses the timestamp. */
    *seconds = value;
    return true;
}

const char *chronvs_phone_feed(chronvs_phone_rx_t *rx, uint8_t byte) {
    if (byte == '\n') {
        if (rx->length && rx->line[rx->length - 1] == '\r') --rx->length;
        rx->line[rx->length] = '\0';
        const char *line = rx->overflow ? NULL : rx->line;
        if (rx->overflow) ++rx->dropped;
        /* Espruino's silent command prefix is optional. */
        if (line && *line == '\x10') ++line;
        rx->length = 0;
        rx->overflow = false;
        return line;
    }
    if (byte == '\0' || rx->length == sizeof(rx->line) - 1) rx->overflow = true;
    if (!rx->overflow) rx->line[rx->length++] = byte;
    return NULL;
}

const char *chronvs_phone_command_text(unsigned command) {
    /* Gadgetbridge strips the byte before LF, expecting Espruino's CRLF. */
    static const char *const messages[CHRONVS_PHONE_COMMAND_COUNT] = {
        [CHRONVS_PHONE_PLAY_PAUSE] = "{\"t\":\"music\",\"n\":\"playpause\"}\r\n",
        [CHRONVS_PHONE_PREVIOUS] = "{\"t\":\"music\",\"n\":\"previous\"}\r\n",
        [CHRONVS_PHONE_NEXT] = "{\"t\":\"music\",\"n\":\"next\"}\r\n",
        [CHRONVS_PHONE_RING] = "{\"t\":\"findPhone\",\"n\":true}\r\n",
        [CHRONVS_PHONE_STOP_RING] = "{\"t\":\"findPhone\",\"n\":false}\r\n",
        [CHRONVS_PHONE_VOLUME_DOWN] = "{\"t\":\"music\",\"n\":\"volumedown\"}\r\n",
        [CHRONVS_PHONE_VOLUME_UP] = "{\"t\":\"music\",\"n\":\"volumeup\"}\r\n",
        [CHRONVS_PHONE_CALL_ACCEPT] = "{\"t\":\"call\",\"n\":\"ACCEPT\"}\r\n",
        [CHRONVS_PHONE_CALL_REJECT] = "{\"t\":\"call\",\"n\":\"REJECT\"}\r\n",
        [CHRONVS_PHONE_CALL_END] = "{\"t\":\"call\",\"n\":\"END\"}\r\n",
        [CHRONVS_PHONE_RINGER_NORMAL] = "{\"t\":\"chronvs-cmd\",\"n\":\"ring-normal\"}\r\n",
        [CHRONVS_PHONE_RINGER_VIBRATE] = "{\"t\":\"chronvs-cmd\",\"n\":\"ring-vibrate\"}\r\n",
        [CHRONVS_PHONE_RINGER_SILENT] = "{\"t\":\"chronvs-cmd\",\"n\":\"ring-silent\"}\r\n",
        [CHRONVS_PHONE_CAMERA_OPEN] = "{\"t\":\"chronvs-cmd\",\"n\":\"camera-open\"}\r\n",
        [CHRONVS_PHONE_CAMERA_SHOOT] = "{\"t\":\"chronvs-cmd\",\"n\":\"camera-shoot\"}\r\n",
        [CHRONVS_PHONE_CAMERA_CLOSE] = "{\"t\":\"chronvs-cmd\",\"n\":\"camera-close\"}\r\n",
    };
    return command < CHRONVS_PHONE_COMMAND_COUNT ? messages[command] : NULL;
}

/* Decodes one UTF-8 character; invalid bytes become '?'. */
static unsigned next_code(const unsigned char **text) {
    const unsigned char *p = *text;
    unsigned code = *p++, extra = code >= 0xf0 ? 3 : code >= 0xe0 ? 2 : code >= 0xc0 ? 1 : 0;
    if (code >= 0x80 && !extra) code = '?';
    else if (extra) {
        code &= 0x3f >> extra;
        for (; extra; --extra, ++p) {
            if ((*p & 0xc0) != 0x80) { code = '?'; break; }
            code = (code << 6) | (*p & 0x3f);
        }
    }
    *text = p;
    return code;
}

/* Appends message as a JSON string body plus "}CRLF after out[0..length).
 * lines keeps line breaks as \n (notes); otherwise they become spaces. */
/* Appends message JSON-escaped at out + used, at most budget bytes of it
 * (whole characters), leaving room for tail bytes. Returns the new length,
 * or 0 if it does not fit. */
static size_t append_escaped(char *out, size_t capacity, size_t used, const char *message, bool lines,
                             size_t budget, size_t tail) {
    const size_t start = used;
    for (const unsigned char *p = (const unsigned char *)message; *p;) {
        unsigned code = next_code(&p);
        char piece[16];
        if (code == '"' || code == '\\') snprintf(piece, sizeof(piece), "\\%c", (char)code);
        else if (lines && code == '\n') snprintf(piece, sizeof(piece), "\\n");
        else if (code >= ' ' && code < 0x7f) snprintf(piece, sizeof(piece), "%c", (char)code);
        else if (code < ' ') snprintf(piece, sizeof(piece), " ");
        else if (code < 0x10000) snprintf(piece, sizeof(piece), "\\u%04x", code);
        else {
            code -= 0x10000;
            snprintf(piece, sizeof(piece), "\\u%04x\\u%04x", 0xd800 + (code >> 10), 0xdc00 + (code & 0x3ff));
        }
        const size_t piece_length = strlen(piece);
        if (used - start + piece_length > budget) break;
        if (used + piece_length + tail > capacity) return 0;
        memcpy(out + used, piece, piece_length);
        used += piece_length;
    }
    return used;
}

static size_t finish_text(char *out, size_t capacity, int length, const char *message, bool lines) {
    if (length < 0 || (size_t)length >= capacity) return 0;
    const size_t used = append_escaped(out, capacity, (size_t)length, message, lines, SIZE_MAX, 5);
    if (!used) return 0;
    memcpy(out + used, "\"}\r\n", 5); /* Four bytes plus the terminator. */
    return used + 4;
}

size_t chronvs_phone_alarms_text(char *out, size_t capacity, const chronvs_phone_watch_alarm_t *items,
                                 unsigned count) {
    int used = snprintf(out, capacity, "{\"t\":\"chronvs-alarms\",\"a\":[");
    for (unsigned i = 0; used > 0 && (size_t)used < capacity && i < count; ++i)
        used += snprintf(out + used, capacity - (size_t)used, "%s{\"h\":%u,\"m\":%u,\"d\":%u}", i ? "," : "",
                         items[i].hour, items[i].minute, items[i].days);
    if (used > 0 && (size_t)used < capacity) used += snprintf(out + used, capacity - (size_t)used, "]}\r\n");
    return used > 0 && (size_t)used < capacity ? (size_t)used : 0;
}

size_t chronvs_phone_reminders_text(char *out, size_t capacity, const chronvs_phone_reminder_t *items,
                                    unsigned count) {
    int length = snprintf(out, capacity, "{\"t\":\"chronvs-reminders\",\"r\":[");
    if (length < 0 || (size_t)length >= capacity) return 0;
    size_t used = (size_t)length;
    for (unsigned i = 0; i < count; ++i) {
        const chronvs_phone_reminder_t *r = &items[i];
        length = snprintf(out + used, capacity - used, "%s{\"at\":\"20%02u-%02u-%02uT%02u:%02u\",\"done\":%u,\"s\":\"",
                          i ? "," : "", r->year, r->month, r->day, r->hour, r->minute, r->done ? 1u : 0u);
        if (length < 0 || used + (size_t)length >= capacity) return 0;
        used = append_escaped(out, capacity, used + (size_t)length, r->title, false,
                              CHRONVS_PHONE_REMINDER_TITLE_BUDGET, 8);
        if (!used) return 0;
        memcpy(out + used, "\"}", 2);
        used += 2;
    }
    if (used + 5 > capacity) return 0;
    memcpy(out + used, "]}\r\n", 5);
    return used + 4;
}

static size_t finish_message(char *out, size_t capacity, int length, const char *message) {
    return finish_text(out, capacity, length, message, false);
}

size_t chronvs_phone_note_text(char *out, size_t capacity, unsigned slot, uint32_t revision, const char *text) {
    const int length = snprintf(out, capacity, "{\"t\":\"chronvs-note\",\"slot\":%u,\"rev\":%lu,\"text\":\"",
                                slot, (unsigned long)revision);
    return finish_text(out, capacity, length, text, true);
}

size_t chronvs_phone_reply_text(char *out, size_t capacity, int32_t id, const char *message) {
    const int length = snprintf(out, capacity, "{\"t\":\"notify\",\"id\":%ld,\"n\":\"REPLY\",\"msg\":\"",
                                (long)id);
    return finish_message(out, capacity, length, message);
}

size_t chronvs_phone_sms_text(char *out, size_t capacity, const char *phone, const char *message) {
    char number[24];
    size_t digits = 0, kept = 0;
    for (const char *p = phone; *p && kept + 1 < sizeof(number); ++p) {
        if (*p >= '0' && *p <= '9') { number[kept++] = *p; ++digits; }
        else if (*p == '+' && !kept) number[kept++] = '+';
    }
    number[kept] = '\0';
    if (!digits) return 0;
    const int length = snprintf(out, capacity, "{\"t\":\"notify\",\"n\":\"REPLY\",\"tel\":\"%s\",\"msg\":\"",
                                number);
    return finish_message(out, capacity, length, message);
}
