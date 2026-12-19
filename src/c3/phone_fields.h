#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct { const char *start, *end; } chronvs_phone_span_t;
typedef enum { CHRONVS_FIELD_INVALID, CHRONVS_FIELD_END, CHRONVS_FIELD_NEXT } chronvs_phone_field_result_t;

const char *chronvs_phone_skip_space(const char *p);
chronvs_phone_field_result_t chronvs_phone_next_field(const char **cursor,
    chronvs_phone_span_t *key, chronvs_phone_span_t *value);
bool chronvs_phone_span_equal(chronvs_phone_span_t value, const char *text);
void chronvs_phone_read_text(chronvs_phone_span_t value, char *text, size_t capacity);
bool chronvs_phone_read_int(chronvs_phone_span_t value, int32_t *out);
const char *chronvs_phone_value_end(const char *p);
