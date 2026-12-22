#pragma once

/* Data the Gadgetbridge Chronvs fork keeps in step with the watch: SMS
 * contacts, watch settings and the notes (docs/gadgetbridge-fork.md). Pure
 * functions, any task.
 *
 * Phone -> watch:
 *   GB({"t":"chronvs-contacts","c":[{"n":"NAME","p":"+5511..."},...]})  replaces the list
 *   GB({"t":"chronvs-cfg","light":50,"power":1})  light 0 (ECO), 35, 50, 75 or 100;
 *                                                  power 0 (15 s), 1 (30 s), 2 (always on)
 *   GB({"t":"chronvs-note-get","slot":N})          asks for one note
 *   GB({"t":"chronvs-note","slot":N,"text":"..."}) writes one note ("" removes it)
 * Watch -> phone:
 *   {"t":"chronvs-notes","rev":[r0,...,r11]}       revision of each slot, 0 empty;
 *                                                  after the hello and every change
 *   {"t":"chronvs-note","slot":N,"rev":R,"text":"..."}  answer to note-get
 *
 * Screenshot: GB({"t":"chronvs-shot"}) asks for one; the watch answers
 *   {"t":"chronvs-shot","i":SEQ,"d":"BASE64"} ... {"t":"chronvs-shot","end":BYTES}
 * or {"t":"chronvs-shot","err":1}. The bytes are row records:
 *   y, x, runs, then runs x (count 1..240, RGB565 big-endian high, low). */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "services/Notas_service.h"
#include "services/phone_contacts.h"

typedef enum {
    CHRONVS_SYNC_LINE_NONE,
    CHRONVS_SYNC_LINE_CONTACTS,
    CHRONVS_SYNC_LINE_CONFIG,
    CHRONVS_SYNC_LINE_NOTE_GET,
    CHRONVS_SYNC_LINE_NOTE_PUT,
    CHRONVS_SYNC_LINE_SHOT,
} chronvs_sync_line_kind_t;

typedef struct {
    int8_t light; /* -1 unchanged, 0 ECO, 35, 50, 75, 100. */
    int8_t power; /* -1 unchanged, 0..2. */
} chronvs_sync_config_t;

/* Kind of a GB({...}) line, without copying anything. */
chronvs_sync_line_kind_t chronvs_phone_sync_kind(const char *line);
/* Up to CHRONVS_PHONE_CONTACT_LIMIT contacts; false if the line is invalid. */
bool chronvs_phone_sync_parse_contacts(const char *line, chronvs_phone_contact_t *out, unsigned *count);
bool chronvs_phone_sync_parse_config(const char *line, chronvs_sync_config_t *out);
/* NOTE_GET: slot only; NOTE_PUT: slot and text (text may be NULL to skip it). */
bool chronvs_phone_sync_parse_note(const char *line, unsigned *slot, char *text, size_t capacity);
/* {"t":"chronvs-notes","rev":[...]} + CRLF; 0 if it does not fit. */
size_t chronvs_phone_sync_notes_text(char *out, size_t capacity, const uint32_t *revisions);
/* One screenshot row record from count pixels of two bytes each, in the
 * order the display gets them (high byte first). 0 if it does not fit. */
size_t chronvs_phone_shot_row(uint8_t *out, size_t capacity, unsigned x, unsigned y,
                              const uint8_t *pixels, unsigned count);
/* {"t":"chronvs-shot","i":seq,"d":"BASE64(data)"} + CRLF; 0 if it does not fit. */
size_t chronvs_phone_shot_line(char *out, size_t capacity, unsigned seq, const uint8_t *data, size_t length);
