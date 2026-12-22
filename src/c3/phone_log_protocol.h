#pragma once

/* Serial log over Bluetooth, for the Gadgetbridge Chronvs fork
 * (docs/gadgetbridge-fork.md#logs-do-relógio). Pure functions, any task.
 *
 * Phone -> watch, once per connection, during the Gadgetbridge
 * initialization:
 *   GB({"t":"chronvs","v":1,"log":1})
 * Watch -> phone, while that connection lasts, the log lines kept since the
 * last delivery:
 *   {"t":"chronvs-log","p":POSITION,"lost":BYTES,"msg":"I (123) tag: ...\n..."}
 * POSITION counts every log byte written since boot (32 bits); "lost" is
 * present only when older lines were overwritten before delivery. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    int32_t version; /* Fork protocol version; 0 when absent. */
    bool log;        /* The phone wants the log lines. */
} chronvs_phone_hello_t;

/* True for a GB({"t":"chronvs",...}) line. */
bool chronvs_phone_hello_parse(const char *line, chronvs_phone_hello_t *out);

/* Writes one chronvs-log JSON line ending in CRLF from text[0, length),
 * JSON-escaping it. Takes only whole lines (up to and including '\n') that
 * fit in capacity, so a trailing piece without '\n' waits for the next
 * call; *used receives how many text bytes went in. A first line longer
 * than the space is cut, and text without any '\n' that fits goes whole.
 * Returns the line length, or 0 when capacity cannot hold even the header
 * or there is no text. */
size_t chronvs_phone_log_format(char *out, size_t capacity, uint32_t position, uint32_t lost,
                                const char *text, size_t length, size_t *used);
