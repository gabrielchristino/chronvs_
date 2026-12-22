#include "c3/phone_ota_protocol.h"

#include <stdio.h>
#include <string.h>

#include "c3/phone_fields.h"

chronvs_ota_line_kind_t chronvs_phone_ota_parse(const char *line, chronvs_ota_line_t *out) {
    if (strncmp(line, "GB({", 4) != 0) return CHRONVS_OTA_LINE_NONE;
    chronvs_phone_span_t size = {0}, offset = {0}, data = {0}, state = {0};
    bool update = false, end = false, abort_update = false;
    const char *p = line + 4;
    chronvs_phone_span_t key, value;
    chronvs_phone_field_result_t field;
    while ((field = chronvs_phone_next_field(&p, &key, &value)) == CHRONVS_FIELD_NEXT) {
        if (chronvs_phone_span_equal(key, "t")) {
            if (!chronvs_phone_span_equal(value, "\"chronvs-ota\"")) return CHRONVS_OTA_LINE_NONE;
            update = true;
        } else if (chronvs_phone_span_equal(key, "n")) size = value;
        else if (chronvs_phone_span_equal(key, "o")) offset = value;
        else if (chronvs_phone_span_equal(key, "d")) data = value;
        else if (chronvs_phone_span_equal(key, "end")) end = true;
        else if (chronvs_phone_span_equal(key, "abort")) abort_update = true;
        else if (chronvs_phone_span_equal(key, "state")) state = value;
    }
    if (field != CHRONVS_FIELD_END || !update) return CHRONVS_OTA_LINE_NONE;
    chronvs_ota_line_t result = {0};
    if (state.start) {
        static const char *const codes[] = {
            [CHRONVS_OTA_ANSWER_CHECKING] = "\"checking\"", [CHRONVS_OTA_ANSWER_LATEST] = "\"latest\"",
            [CHRONVS_OTA_ANSWER_ROLLED] = "\"rolled\"", [CHRONVS_OTA_ANSWER_OFFLINE] = "\"offline\"",
            [CHRONVS_OTA_ANSWER_FAILED] = "\"failed\"", [CHRONVS_OTA_ANSWER_SENDING] = "\"sending\"",
        };
        for (unsigned i = 0; i < sizeof(codes) / sizeof(codes[0]); ++i) {
            if (chronvs_phone_span_equal(state, codes[i])) {
                result.answer = (chronvs_ota_answer_t)i;
                *out = result;
                return CHRONVS_OTA_LINE_STATE;
            }
        }
        return CHRONVS_OTA_LINE_NONE;
    }
    if (abort_update) {
        *out = result;
        return CHRONVS_OTA_LINE_ABORT;
    }
    if (end) {
        *out = result;
        return CHRONVS_OTA_LINE_END;
    }
    if (data.start) {
        if (!chronvs_phone_read_int(offset, &result.offset) || result.offset < 0) return CHRONVS_OTA_LINE_NONE;
        if (data.end - data.start < 2 || data.start[0] != '"' || data.end[-1] != '"')
            return CHRONVS_OTA_LINE_NONE;
        result.data = data.start + 1;
        result.data_end = data.end - 1;
        *out = result;
        return CHRONVS_OTA_LINE_CHUNK;
    }
    if (chronvs_phone_read_int(size, &result.size) && result.size > 0) {
        *out = result;
        return CHRONVS_OTA_LINE_START;
    }
    return CHRONVS_OTA_LINE_NONE;
}

size_t chronvs_phone_ota_ack_text(char *out, size_t capacity, uint32_t bytes) {
    const int length = snprintf(out, capacity, "{\"t\":\"chronvs-ota\",\"ack\":%lu}\r\n", (unsigned long)bytes);
    return length > 0 && (size_t)length < capacity ? (size_t)length : 0;
}

size_t chronvs_phone_ota_error_text(char *out, size_t capacity, const char *reason) {
    /* Reasons are fixed ASCII texts of this firmware: no escaping needed. */
    const int length = snprintf(out, capacity, "{\"t\":\"chronvs-ota\",\"err\":\"%s\"}\r\n", reason);
    return length > 0 && (size_t)length < capacity ? (size_t)length : 0;
}
