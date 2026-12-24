#include "services/phone_notifications.h"

#include <stdatomic.h>
#include <string.h>
#include <time.h>
#include "freertos/FreeRTOS.h"

#if __has_include("esp_attr.h")
#include "esp_attr.h"
#else
#define RTC_NOINIT_ATTR /* PC tests. */
#endif

/* In RTC memory, which deep sleep keeps (the link modes and the sleep schedule): sealed
 * with a checksum just before sleeping and checked once at boot, so any
 * other start (power, crash, update) still begins empty. */
#define KEPT_MAGIC 0x4E4F5431u /* "NOT1" */
static RTC_NOINIT_ATTR struct {
    uint32_t magic, n, sum;
    chronvs_phone_notification_t items[CHRONVS_PHONE_NOTIFICATION_LIMIT];
} kept;
static atomic_uint revision;
static uint32_t arrivals;
static int32_t latest_arrival;
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;

static uint32_t checksum(void) {
    uint32_t sum = 2166136261u ^ kept.n;
    const uint8_t *bytes = (const uint8_t *)kept.items;
    for (size_t i = 0; i < sizeof(kept.items); ++i) sum = (sum ^ bytes[i]) * 16777619u;
    return sum;
}

void chronvs_phone_notifications_init(void) {
    const bool valid = kept.magic == KEPT_MAGIC && kept.n <= CHRONVS_PHONE_NOTIFICATION_LIMIT &&
                       kept.sum == checksum();
    if (!valid) memset(&kept, 0, sizeof(kept));
    for (unsigned i = 0; i < kept.n; ++i) { /* Strings stay terminated whatever was kept. */
        kept.items[i].source[sizeof(kept.items[i].source) - 1] = 0;
        kept.items[i].title[sizeof(kept.items[i].title) - 1] = 0;
        kept.items[i].body[sizeof(kept.items[i].body) - 1] = 0;
    }
    kept.magic = 0; /* Unsealed until the next sleep. */
    ++revision;
}

void chronvs_phone_notifications_keep(void) {
    portENTER_CRITICAL(&lock);
    kept.sum = checksum();
    kept.magic = KEPT_MAGIC;
    portEXIT_CRITICAL(&lock);
}

/* Call with the lock held. */
static unsigned find(int32_t id) {
    for (unsigned index = 0; index < kept.n; ++index)
        if (kept.items[index].id == id) return index;
    return kept.n;
}

void chronvs_phone_notifications_put(const chronvs_phone_notification_t *message) {
    chronvs_phone_notification_t entry = *message;
    entry.unread = 1;
    entry.hour = 255;
    const time_t now = time(NULL);
    struct tm local;
    if (now >= 1700000000 && localtime_r(&now, &local)) {
        entry.hour = local.tm_hour;
        entry.minute = local.tm_min;
    }
    portENTER_CRITICAL(&lock);
    unsigned index = find(message->id);
    if (index < kept.n) {
        /* A repeated id is the same conversation with a new message: move it up. */
        memmove(kept.items + 1, kept.items, index * sizeof(kept.items[0]));
    } else {
        if (kept.n < CHRONVS_PHONE_NOTIFICATION_LIMIT) ++kept.n;
        memmove(kept.items + 1, kept.items, (kept.n - 1) * sizeof(kept.items[0]));
    }
    kept.items[0] = entry;
    ++arrivals;
    latest_arrival = entry.id;
    ++revision;
    portEXIT_CRITICAL(&lock);
}

void chronvs_phone_notifications_update(const chronvs_phone_notification_t *message) {
    portENTER_CRITICAL(&lock);
    const unsigned index = find(message->id);
    if (index < kept.n) {
        chronvs_phone_notification_t *entry = &kept.items[index];
        if (message->source[0]) strcpy(entry->source, message->source);
        if (message->title[0]) strcpy(entry->title, message->title);
        if (message->body[0]) strcpy(entry->body, message->body);
        ++revision;
    }
    portEXIT_CRITICAL(&lock);
}

void chronvs_phone_notifications_remove(int32_t id) {
    portENTER_CRITICAL(&lock);
    const unsigned index = find(id);
    if (index < kept.n && !kept.items[index].dismissed) {
        /* WhatsApp clears a whole chat after a reply, including messages the
         * watch has not shown yet: keep them in the history, as read. */
        kept.items[index].dismissed = 1;
        kept.items[index].unread = 0;
        ++revision;
    }
    portEXIT_CRITICAL(&lock);
}

void chronvs_phone_notifications_delete(int32_t id) {
    portENTER_CRITICAL(&lock);
    const unsigned index = find(id);
    if (index < kept.n) {
        --kept.n;
        memmove(kept.items + index, kept.items + index + 1, (kept.n - index) * sizeof(kept.items[0]));
        ++revision;
    }
    portEXIT_CRITICAL(&lock);
}

int32_t chronvs_phone_notifications_reply_target(int32_t id) {
    int32_t target = -1;
    portENTER_CRITICAL(&lock);
    const unsigned index = find(id);
    if (index < kept.n && kept.items[index].reply) {
        const chronvs_phone_notification_t *asked = &kept.items[index];
        if (!asked->replied) target = asked->id;
        /* Newest first: the first unused match is the freshest phone action. */
        for (unsigned i = 0; target < 0 && i < kept.n; ++i) {
            const chronvs_phone_notification_t *e = &kept.items[i];
            if (e->reply && !e->replied && !strcmp(e->source, asked->source) &&
                !strcmp(e->title, asked->title))
                target = e->id;
        }
    }
    portEXIT_CRITICAL(&lock);
    return target;
}

void chronvs_phone_notifications_mark_replied(int32_t id) {
    portENTER_CRITICAL(&lock);
    const unsigned index = find(id);
    if (index < kept.n) kept.items[index].replied = 1;
    portEXIT_CRITICAL(&lock);
}

uint32_t chronvs_phone_notifications_revision(void) { return revision; }

bool chronvs_phone_notifications_get(int32_t id, chronvs_phone_notification_t *message) {
    portENTER_CRITICAL(&lock);
    const unsigned index = find(id);
    if (index < kept.n) *message = kept.items[index];
    portEXIT_CRITICAL(&lock);
    return index < kept.n;
}

unsigned chronvs_phone_notifications_ids(int32_t *ids, unsigned capacity, bool unread_only) {
    unsigned written = 0;
    portENTER_CRITICAL(&lock);
    for (unsigned i = 0; i < kept.n && written < capacity; ++i)
        if (!unread_only || kept.items[i].unread) ids[written++] = kept.items[i].id;
    portEXIT_CRITICAL(&lock);
    return written;
}

unsigned chronvs_phone_notifications_unread(void) {
    unsigned unread = 0;
    portENTER_CRITICAL(&lock);
    for (unsigned i = 0; i < kept.n; ++i) unread += kept.items[i].unread;
    portEXIT_CRITICAL(&lock);
    return unread;
}

void chronvs_phone_notifications_mark_read(int32_t id) {
    portENTER_CRITICAL(&lock);
    const unsigned index = find(id);
    if (index < kept.n && kept.items[index].unread) {
        kept.items[index].unread = 0;
        ++revision;
    }
    portEXIT_CRITICAL(&lock);
}

uint32_t chronvs_phone_notifications_arrivals(int32_t *latest_id) {
    portENTER_CRITICAL(&lock);
    const uint32_t value = arrivals;
    if (latest_id) *latest_id = latest_arrival;
    portEXIT_CRITICAL(&lock);
    return value;
}
