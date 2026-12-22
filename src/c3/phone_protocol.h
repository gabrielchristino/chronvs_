#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    char line[4096];
    size_t length;
    bool overflow;
    unsigned dropped; /* Lines discarded for exceeding the buffer. */
} chronvs_phone_rx_t;

/* The returned line remains valid until the next received byte. */
const char *chronvs_phone_feed(chronvs_phone_rx_t *rx, uint8_t byte);
bool chronvs_phone_parse_time(const char *line, int64_t *seconds);
/* Gadgetbridge line for a watch command, terminated by CRLF; NULL if invalid. */
const char *chronvs_phone_command_text(unsigned command);
/* Writes {"t":"notify","id":N,"n":"REPLY","msg":"..."} with CRLF. Non-ASCII
 * text is sent as \uXXXX escapes. Returns the length, or 0 if it does not fit. */
/* Fits a 120-character reply of emoji (12 escaped bytes each) and the frame. */
#define CHRONVS_PHONE_REPLY_LINE_BYTES 1536
size_t chronvs_phone_reply_text(char *out, size_t capacity, int32_t id, const char *message);
/* {"t":"chronvs-note","slot":N,"rev":R,"text":"..."} + CRLF for the fork's
 * copy of the notes; line breaks stay as \n. 0 if it does not fit. */
/* A 1024-byte note of emoji is 3072 bytes once escaped. */
#define CHRONVS_PHONE_NOTE_LINE_BYTES 3200
size_t chronvs_phone_note_text(char *out, size_t capacity, unsigned slot, uint32_t revision, const char *text);
/* New SMS: {"t":"notify","n":"REPLY","tel":...,"msg":...} + CRLF. Gadgetbridge
 * sends it with SmsManager when it holds the SEND_SMS permission. The number
 * keeps only digits and a leading '+'. Returns 0 if it does not fit or the
 * number has no digit. */
size_t chronvs_phone_sms_text(char *out, size_t capacity, const char *phone, const char *message);
