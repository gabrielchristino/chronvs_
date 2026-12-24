#pragma once

/* Data the Gadgetbridge Chronvs fork keeps in step with the watch: SMS
 * contacts, watch settings and the notes (docs/gadgetbridge-fork.md). Pure
 * functions, any task.
 *
 * Phone -> watch:
 *   GB({"t":"chronvs-contacts","c":[{"n":"NAME","p":"+5511..."},...]})  replaces the list
 *   GB({"t":"chronvs-cfg","light":50,"power":1,"sleep":1,"sleep_from":1380,"sleep_to":420,"link":0})
 *       light 10, 35, 50, 75 or 100; power 0 (15 s), 1 (30 s), 2 (always on);
 *       link 0 (always), 1 (every 2 min), 2 (with the display on); 0 in light was
 *       ECO until 24/12/2026 and means 35;
 *       sleep schedule on (1) or off (0), bedtime and wake-up in minutes of the
 *       day. Every field is optional; the watch sends the same message with all
 *       of them after the hello and on every change made on it.
 *   GB({"t":"chronvs-note-get","slot":N})          asks for one note
 *   GB({"t":"chronvs-note","slot":N,"text":"..."}) writes one note ("" removes it)
 *   GB({"t":"chronvs-face","name":"Digital","bg":"0B1510","els":"time,206,190,4,F2F2E9;..."})
 *       watch face (services/watch_face_spec.h, docs/watch-faces.md); "els":""
 *       returns to the classic dial
 * Watch -> phone:
 *   {"t":"chronvs-notes","rev":[r0,...,r11]}       revision of each slot, 0 empty;
 *                                                  after the hello and every change
 *   {"t":"chronvs-reminders","r":[{"at":"YYYY-MM-DDTHH:MM","done":0,"s":"..."}]}
 *                                                  the watch's reminders (local
 *                                                  time); after the hello and
 *                                                  every change
 *   {"t":"chronvs-alarms","a":[{"h":7,"m":0,"d":62}]}  the watch's own alarms;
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
    CHRONVS_SYNC_LINE_FACE,
} chronvs_sync_line_kind_t;

typedef struct {
    int8_t light; /* -1 unchanged, 10, 35, 50, 75, 100 (0, the old ECO, is 35). */
    int8_t power; /* -1 unchanged, 0..2. */
    int8_t sleep; /* -1 unchanged, 0 off, 1 on. */
    int16_t sleep_from, sleep_to; /* -1 unchanged, 0..1439. */
    int8_t link; /* -1 unchanged, 0..2 (chronvs_link_mode_t). */
} chronvs_sync_config_t;

/* Kind of a GB({...}) line, without copying anything. */
chronvs_sync_line_kind_t chronvs_phone_sync_kind(const char *line);
/* Up to CHRONVS_PHONE_CONTACT_LIMIT contacts; false if the line is invalid. */
bool chronvs_phone_sync_parse_contacts(const char *line, chronvs_phone_contact_t *out, unsigned *count);
bool chronvs_phone_sync_parse_config(const char *line, chronvs_sync_config_t *out);
/* NOTE_GET: slot only; NOTE_PUT: slot and text (text may be NULL to skip it). */
bool chronvs_phone_sync_parse_note(const char *line, unsigned *slot, char *text, size_t capacity);
/* Face name, background and element string (truncated to the capacities);
 * false if the line is invalid or the colour malformed. */
bool chronvs_phone_sync_parse_face(const char *line, char *name, size_t name_capacity,
                                   uint32_t *background, char *spec, size_t spec_capacity);
/* {"t":"chronvs-notes","rev":[...]} + CRLF; 0 if it does not fit. */
size_t chronvs_phone_sync_notes_text(char *out, size_t capacity, const uint32_t *revisions);
/* One screenshot row record from count pixels of two bytes each, in the
 * order the display gets them (high byte first). 0 if it does not fit. */
size_t chronvs_phone_shot_row(uint8_t *out, size_t capacity, unsigned x, unsigned y,
                              const uint8_t *pixels, unsigned count);
/* {"t":"chronvs-shot","i":seq,"d":"BASE64(data)"} + CRLF; 0 if it does not fit. */
size_t chronvs_phone_shot_line(char *out, size_t capacity, unsigned seq, const uint8_t *data, size_t length);
