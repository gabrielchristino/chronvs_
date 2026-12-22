#pragma once

/* Firmware update over Bluetooth from the Gadgetbridge Chronvs fork
 * (docs/ota.md). Pure functions, any task.
 *
 * Phone -> watch:
 *   GB({"t":"chronvs-ota","n":BYTES})                 start, image size
 *   GB({"t":"chronvs-ota","o":OFFSET,"d":"BASE64"})   chunk, in order
 *   GB({"t":"chronvs-ota","end":1})                   all sent: verify and boot it
 *   GB({"t":"chronvs-ota","abort":1})                 give up
 *   GB({"t":"chronvs-ota","state":"CODE"})            answer to "check": checking,
 *        latest, rolled (that release failed before), offline, failed, sending
 * Watch -> phone:
 *   {"t":"chronvs-ota","ack":BYTES}     bytes written so far (flow control)
 *   {"t":"chronvs-ota","ok":1}          verified; the watch restarts into it
 *   {"t":"chronvs-ota","err":"TEXT"}    stopped; the running firmware stays
 *   {"t":"chronvs-ota","check":1}       look for a release now (Ajustes)
 *   {"t":"chronvs-ver","fw":"DATE TIME","part":"ota_0"}   after the hello */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    CHRONVS_OTA_LINE_NONE, /* Not an update line, or invalid. */
    CHRONVS_OTA_LINE_START,
    CHRONVS_OTA_LINE_CHUNK,
    CHRONVS_OTA_LINE_END,
    CHRONVS_OTA_LINE_ABORT,
    CHRONVS_OTA_LINE_STATE,
} chronvs_ota_line_kind_t;

/* Answers to a check asked by the watch, in the order of a normal check. */
typedef enum {
    CHRONVS_OTA_ANSWER_CHECKING,
    CHRONVS_OTA_ANSWER_LATEST,
    CHRONVS_OTA_ANSWER_ROLLED,
    CHRONVS_OTA_ANSWER_OFFLINE,
    CHRONVS_OTA_ANSWER_FAILED,
    CHRONVS_OTA_ANSWER_SENDING,
} chronvs_ota_answer_t;

typedef struct {
    int32_t size;                /* START */
    int32_t offset;              /* CHUNK */
    const char *data, *data_end; /* CHUNK: Base64 text, quotes excluded. */
    chronvs_ota_answer_t answer; /* STATE */
} chronvs_ota_line_t;

chronvs_ota_line_kind_t chronvs_phone_ota_parse(const char *line, chronvs_ota_line_t *out);

/* The reply lines, ending in CRLF. Return the length, or 0 if it does not fit. */
size_t chronvs_phone_ota_ack_text(char *out, size_t capacity, uint32_t bytes);
size_t chronvs_phone_ota_error_text(char *out, size_t capacity, const char *reason);
#define CHRONVS_OTA_CHECK_LINE "{\"t\":\"chronvs-ota\",\"check\":1}\r\n"
