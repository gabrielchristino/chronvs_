#include "services/phone_notifications.h"

#include <stdatomic.h>
#include <string.h>
#include <time.h>
#include "freertos/FreeRTOS.h"

static chronvs_phone_notification_t inbox[CHRONVS_PHONE_NOTIFICATION_LIMIT];
static unsigned count;
static atomic_uint revision;
static uint32_t arrivals;
static int32_t latest_arrival;
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;

/* Call with the lock held. */
static unsigned find(int32_t id) {
    for (unsigned index = 0; index < count; ++index)
        if (inbox[index].id == id) return index;
    return count;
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
    if (index < count) {
        /* A repeated id is the same conversation with a new message: move it up. */
        memmove(inbox + 1, inbox, index * sizeof(inbox[0]));
    } else {
        if (count < CHRONVS_PHONE_NOTIFICATION_LIMIT) ++count;
        memmove(inbox + 1, inbox, (count - 1) * sizeof(inbox[0]));
    }
    inbox[0] = entry;
    ++arrivals;
    latest_arrival = entry.id;
    ++revision;
    portEXIT_CRITICAL(&lock);
}

void chronvs_phone_notifications_update(const chronvs_phone_notification_t *message) {
    portENTER_CRITICAL(&lock);
    const unsigned index = find(message->id);
    if (index < count) {
        chronvs_phone_notification_t *entry = &inbox[index];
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
    if (index < count && !inbox[index].dismissed) {
        /* WhatsApp clears a whole chat after a reply, including messages the
         * watch has not shown yet: keep them in the history, as read. */
        inbox[index].dismissed = 1;
        inbox[index].unread = 0;
        ++revision;
    }
    portEXIT_CRITICAL(&lock);
}

void chronvs_phone_notifications_delete(int32_t id) {
    portENTER_CRITICAL(&lock);
    const unsigned index = find(id);
    if (index < count) {
        --count;
        memmove(inbox + index, inbox + index + 1, (count - index) * sizeof(inbox[0]));
        ++revision;
    }
    portEXIT_CRITICAL(&lock);
}

int32_t chronvs_phone_notifications_reply_target(int32_t id) {
    int32_t target = -1;
    portENTER_CRITICAL(&lock);
    const unsigned index = find(id);
    if (index < count && inbox[index].reply) {
        const chronvs_phone_notification_t *asked = &inbox[index];
        if (!asked->replied) target = asked->id;
        /* Newest first: the first unused match is the freshest phone action. */
        for (unsigned i = 0; target < 0 && i < count; ++i) {
            const chronvs_phone_notification_t *e = &inbox[i];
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
    if (index < count) inbox[index].replied = 1;
    portEXIT_CRITICAL(&lock);
}

uint32_t chronvs_phone_notifications_revision(void) { return revision; }

bool chronvs_phone_notifications_get(int32_t id, chronvs_phone_notification_t *message) {
    portENTER_CRITICAL(&lock);
    const unsigned index = find(id);
    if (index < count) *message = inbox[index];
    portEXIT_CRITICAL(&lock);
    return index < count;
}

unsigned chronvs_phone_notifications_ids(int32_t *ids, unsigned capacity, bool unread_only) {
    unsigned written = 0;
    portENTER_CRITICAL(&lock);
    for (unsigned i = 0; i < count && written < capacity; ++i)
        if (!unread_only || inbox[i].unread) ids[written++] = inbox[i].id;
    portEXIT_CRITICAL(&lock);
    return written;
}

unsigned chronvs_phone_notifications_unread(void) {
    unsigned unread = 0;
    portENTER_CRITICAL(&lock);
    for (unsigned i = 0; i < count; ++i) unread += inbox[i].unread;
    portEXIT_CRITICAL(&lock);
    return unread;
}

void chronvs_phone_notifications_mark_read(int32_t id) {
    portENTER_CRITICAL(&lock);
    const unsigned index = find(id);
    if (index < count && inbox[index].unread) {
        inbox[index].unread = 0;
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
