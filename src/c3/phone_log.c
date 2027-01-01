#include "c3/phone_log.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "c3/phone_log_protocol.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

/* 12 KiB of lines: about 2 h of failed Bluetooth windows with the phone away
 * (one line of some 220 bytes every 2.5 min). */
enum { RING_BYTES = 12288, LINE_BYTES = 288, SEND_TEXT_BYTES = 480, SEND_LINE_BYTES = 640 };

static char ring[RING_BYTES];
/* Absolute byte positions since boot: [tail, head) is kept, delivered < sent. */
static uint32_t head, tail, sent;
static uint32_t lost_unreported; /* Overwritten before delivery, not yet told. */
static SemaphoreHandle_t lock;
static vprintf_like_t serial_output;
static char line[LINE_BYTES]; /* Formatting buffer, used under the lock. */

static uint8_t ring_at(uint32_t position) { return (uint8_t)ring[position % RING_BYTES]; }

/* Drops whole lines from the oldest end until `needed` bytes fit. */
static void make_room(uint32_t needed) {
    while (head - tail + needed > RING_BYTES) {
        while (tail != head && ring_at(tail) != '\n') ++tail;
        if (tail != head) ++tail;
    }
}

/* Info lines left out: NimBLE would echo every notification this log sends,
 * and the Wi-Fi libraries print the network name and addresses. Their
 * warnings and errors are kept. The app list at each boot and the three
 * controller lines at each window only push useful lines out of the ring. */
static bool quiet_info(const char *text) {
    static const char *const tags[] = {") NimBLE: ", ") wifi:", ") wifi_init: ", ") phy_init: ",
                                       ") pp: ", ") net80211: ", ") BLE_INIT: ", ") app_manager: Registered app: "};
    for (size_t i = 0; i < sizeof(tags) / sizeof(tags[0]); ++i)
        if (strstr(text, tags[i])) return true;
    return false;
}

/* Stores one complete line. A line that starts like "X (time) tag:" is
 * kept for info, warnings and errors (see quiet_info). Other lines continue
 * the previous entry (messages with a line break) and follow its decision. */
static void store(const char *text, size_t length) { /* text[length] is NUL. */
    static bool last_kept;
    if (!length) return;
    const bool header = length > 3 && text[1] == ' ' && text[2] == '(' &&
        (text[0] == 'I' || text[0] == 'W' || text[0] == 'E' || text[0] == 'D' || text[0] == 'V');
    if (header) {
        last_kept = text[0] == 'I' || text[0] == 'W' || text[0] == 'E';
        if (text[0] == 'I' && quiet_info(text)) last_kept = false;
    }
    if (!last_kept) return;
    make_room((uint32_t)length + 1);
    for (size_t i = 0; i < length; ++i) ring[(head + i) % RING_BYTES] = text[i];
    ring[(head + length) % RING_BYTES] = '\n';
    head += (uint32_t)length + 1;
}

/* Joins the pieces of one log line (some libraries print the prefix and
 * the message in separate calls) and drops the ANSI colors. A piece cut by
 * the formatting buffer lost its line break, so it ends the line here. */
static void keep(const char *text, bool cut) {
    static char pending[LINE_BYTES]; /* Under the lock, off the caller's stack. */
    static size_t length;
    static bool in_escape;
    for (const char *p = text; *p; ++p) {
        if (in_escape) {
            in_escape = *p != 'm';
        } else if (*p == '\033') {
            in_escape = true;
        } else if (*p == '\n') {
            pending[length] = '\0';
            store(pending, length);
            length = 0;
        } else if (*p != '\r' && length < sizeof(pending) - 1) {
            pending[length++] = *p;
        }
    }
    if (cut) {
        in_escape = false;
        pending[length] = '\0';
        store(pending, length);
        length = 0;
    }
}

static int log_output(const char *format, va_list arguments) {
    va_list copy;
    va_copy(copy, arguments);
    const int written = serial_output(format, arguments);
    /* Never wait: a contended line goes to the serial only. */
    if (lock && xSemaphoreTake(lock, 0) == pdTRUE) {
        const int needed = vsnprintf(line, sizeof(line), format, copy);
        keep(line, needed >= (int)sizeof(line));
        xSemaphoreGive(lock);
    }
    va_end(copy);
    return written;
}

void chronvs_phone_log_init(void) {
    if (lock) return;
    lock = xSemaphoreCreateMutex();
    if (!lock) return;
    serial_output = esp_log_set_vprintf(log_output);
}

bool chronvs_phone_log_pending(void) {
    if (!lock || xSemaphoreTake(lock, pdMS_TO_TICKS(20)) != pdTRUE) return false;
    const bool pending = head != sent && head != tail;
    xSemaphoreGive(lock);
    return pending;
}

bool chronvs_phone_log_send(uint16_t connection, chronvs_phone_log_write_t write) {
    static char text[SEND_TEXT_BYTES], message[SEND_LINE_BYTES]; /* Bluetooth task only. */
    if (!lock || xSemaphoreTake(lock, pdMS_TO_TICKS(20)) != pdTRUE) return false;
    if ((int32_t)(tail - sent) > 0) {
        lost_unreported += tail - sent;
        sent = tail;
    }
    const uint32_t start = sent, lost = lost_unreported;
    size_t length = 0;
    while (start + length != head && length < sizeof(text)) {
        text[length] = (char)ring_at(start + length);
        ++length;
    }
    xSemaphoreGive(lock);
    if (!length) return false;
    size_t used = 0;
    if (!chronvs_phone_log_format(message, sizeof(message), start, lost, text, length, &used) ||
        !write(connection, message))
        return false;
    xSemaphoreTake(lock, portMAX_DELAY);
    /* Lines overwritten meanwhile are reported as lost on the next call. */
    if (sent == start) sent = start + (uint32_t)used;
    lost_unreported -= lost;
    const bool more = sent != head;
    xSemaphoreGive(lock);
    return more;
}
