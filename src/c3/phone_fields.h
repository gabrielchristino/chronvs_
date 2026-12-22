#pragma once

/* Allocation-free reader for the flat JavaScript objects that Gadgetbridge
 * sends in GB({...}) lines. Values are read in place as spans of the line;
 * nested objects and arrays are skipped whole. Pure functions, any task. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* [start, end) of a key or raw value inside the line (strings keep quotes). */
typedef struct { const char *start, *end; } chronvs_phone_span_t;
typedef enum { CHRONVS_FIELD_INVALID, CHRONVS_FIELD_END, CHRONVS_FIELD_NEXT } chronvs_phone_field_result_t;

const char *chronvs_phone_skip_space(const char *p);
/* Reads the next "key":value pair at *cursor, just after "{" or a previous
 * field, and advances the cursor. END at the closing "}", INVALID on
 * malformed input. */
chronvs_phone_field_result_t chronvs_phone_next_field(const char **cursor,
    chronvs_phone_span_t *key, chronvs_phone_span_t *value);
/* Exact match of a span with text; compare string values with their quotes,
 * as in chronvs_phone_span_equal(value, "\"notify\""). */
bool chronvs_phone_span_equal(chronvs_phone_span_t value, const char *text);
/* Decodes a string value ("..." with \x, \u and surrogate escapes, or
 * atob("...")) into UTF-8, truncating to capacity - 1 bytes. Other values
 * give an empty string. */
void chronvs_phone_read_text(chronvs_phone_span_t value, char *text, size_t capacity);
/* Same, keeping \n as line breaks (notes). */
void chronvs_phone_read_lines(chronvs_phone_span_t value, char *text, size_t capacity);
/* Whole decimal int32 value; false otherwise. */
bool chronvs_phone_read_int(chronvs_phone_span_t value, int32_t *out);
/* End of the value starting at p (the next top-level ",", "}" or "]"). */
const char *chronvs_phone_value_end(const char *p);
