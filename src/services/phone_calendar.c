#include "services/phone_calendar.h"

#include <stdatomic.h>
#include <string.h>
#include <time.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "nvs.h"

static const char *TAG = "chronvs_calendar";
static const char *const KEY = "phone_events_v1";
/* An alert is still useful shortly after the start (e.g. after a BLE window). */
enum { ALERT_GRACE_S = 600, KEEP_AFTER_END_S = 86400, CLOCK_VALID_S = 1700000000 };

typedef struct {
    uint8_t count;
    chronvs_phone_event_t events[CHRONVS_PHONE_EVENT_LIMIT];
} bank_t;

static bank_t bank;
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static atomic_uint revision;
static bool dirty;
static int64_t save_after_us;
static nvs_handle_t storage;
static int32_t pending[4];
static unsigned pending_count;

static uint32_t end_of(const chronvs_phone_event_t *e) {
    return e->start + (e->all_day && !e->duration ? 86400 : e->duration);
}

static uint32_t now_utc(void) {
    const time_t now = time(NULL);
    return now >= CLOCK_VALID_S ? (uint32_t)now : 0;
}

/* Call with the lock held. */
static void changed(void) {
    dirty = true;
    save_after_us = esp_timer_get_time() + 2000000;
    ++revision;
}

static unsigned find(int32_t id) {
    for (unsigned i = 0; i < bank.count; ++i)
        if (bank.events[i].id == id) return i;
    return bank.count;
}

void chronvs_phone_calendar_init(void) {
    memset(&bank, 0, sizeof(bank));
    if (nvs_open("aion", NVS_READWRITE, &storage) != ESP_OK) {
        storage = 0;
        return;
    }
    size_t size = sizeof(bank);
    if (nvs_get_blob(storage, KEY, &bank, &size) != ESP_OK || size != sizeof(bank) ||
        bank.count > CHRONVS_PHONE_EVENT_LIMIT) {
        memset(&bank, 0, sizeof(bank));
    }
    for (unsigned i = 0; i < bank.count; ++i) {
        chronvs_phone_event_t *e = &bank.events[i];
        e->title[sizeof(e->title) - 1] = e->location[sizeof(e->location) - 1] = '\0';
    }
    ++revision;
}

void chronvs_phone_calendar_put(const chronvs_phone_event_t *event) {
    const uint32_t now = now_utc();
    ESP_LOGI(TAG, "Phone event %ld received: start %lu UTC, %lu s%s", (long)event->id,
             (unsigned long)event->start, (unsigned long)event->duration, event->all_day ? ", all day" : "");
    if (now && end_of(event) + KEEP_AFTER_END_S < now) return;
    chronvs_phone_event_t copy = *event;
    copy.alerted = 0;
    portENTER_CRITICAL(&lock);
    unsigned slot = find(event->id);
    if (slot < bank.count) {
        /* Gadgetbridge resends known events; keep the alert state when unchanged. */
        if (bank.events[slot].start == copy.start) copy.alerted = bank.events[slot].alerted;
    } else if (bank.count < CHRONVS_PHONE_EVENT_LIMIT) {
        slot = bank.count++;
    } else {
        /* Full: replace an ended event, else the latest one if this starts earlier. */
        unsigned victim = 0;
        for (unsigned i = 1; i < bank.count; ++i) {
            const bool ended = now && end_of(&bank.events[i]) < now;
            const bool victim_ended = now && end_of(&bank.events[victim]) < now;
            if ((ended && !victim_ended) ||
                (ended == victim_ended && bank.events[i].start > bank.events[victim].start)) victim = i;
        }
        const bool victim_ended = now && end_of(&bank.events[victim]) < now;
        slot = victim_ended || copy.start < bank.events[victim].start ? victim : bank.count;
    }
    if (slot < bank.count && memcmp(&bank.events[slot], &copy, sizeof(copy))) {
        bank.events[slot] = copy;
        changed();
    }
    portEXIT_CRITICAL(&lock);
}

void chronvs_phone_calendar_remove(int32_t id) {
    portENTER_CRITICAL(&lock);
    const unsigned slot = find(id);
    if (slot < bank.count) {
        memmove(&bank.events[slot], &bank.events[slot + 1], (bank.count - slot - 1) * sizeof(bank.events[0]));
        memset(&bank.events[--bank.count], 0, sizeof(bank.events[0]));
        changed();
    }
    portEXIT_CRITICAL(&lock);
}

int64_t chronvs_phone_calendar_next_alert(void) {
    const uint32_t now = now_utc();
    if (!now) return -1;
    int64_t best = -1;
    portENTER_CRITICAL(&lock);
    for (unsigned i = 0; i < bank.count; ++i) {
        const chronvs_phone_event_t *e = &bank.events[i];
        if (e->alerted || e->all_day || e->start <= now) continue;
        if (best < 0 || e->start - now < best) best = e->start - now;
    }
    portEXIT_CRITICAL(&lock);
    return best;
}

void chronvs_phone_calendar_poll(void) {
    const uint32_t now = now_utc();
    const int64_t now_us = esp_timer_get_time();
    portENTER_CRITICAL(&lock);
    if (now) {
        for (unsigned i = 0; i < bank.count;) {
            chronvs_phone_event_t *e = &bank.events[i];
            if (end_of(e) + KEEP_AFTER_END_S < now) {
                memmove(e, e + 1, (bank.count - i - 1) * sizeof(*e));
                memset(&bank.events[--bank.count], 0, sizeof(*e));
                changed();
                continue;
            }
            if (!e->alerted && !e->all_day && now >= e->start) {
                /* Missed events (e.g. synced late) are marked without alerting. */
                if (now < e->start + ALERT_GRACE_S && pending_count < sizeof(pending) / sizeof(pending[0]))
                    pending[pending_count++] = e->id;
                e->alerted = 1;
                changed();
            }
            ++i;
        }
    }
    const bool save = dirty && now_us >= save_after_us;
    if (save) dirty = false;
    portEXIT_CRITICAL(&lock);
    if (!save) return;
    /* NVS cannot run under the spinlock, so the bank is written as it stands,
     * without a 1.2 KB copy. A change from the BLE host during the write may
     * tear what is stored, but changed() sets dirty again, so the bank is
     * written once more two seconds later. */
    if (!storage || nvs_set_blob(storage, KEY, &bank, sizeof(bank)) != ESP_OK ||
        nvs_commit(storage) != ESP_OK) {
        ESP_LOGW(TAG, "Could not save phone events");
        portENTER_CRITICAL(&lock);
        dirty = true;
        save_after_us = now_us + 30000000;
        portEXIT_CRITICAL(&lock);
    } else {
        ESP_LOGI(TAG, "Phone events saved: %u", (unsigned)bank.count);
    }
}

uint32_t chronvs_phone_calendar_revision(void) { return revision; }

bool chronvs_phone_calendar_get(unsigned index, chronvs_phone_event_t *event) {
    bool found = false;
    portENTER_CRITICAL(&lock);
    if (index < bank.count) {
        /* Rank by start time, then id, without allocating an order array. */
        for (unsigned i = 0; i < bank.count && !found; ++i) {
            const chronvs_phone_event_t *e = &bank.events[i];
            unsigned rank = 0;
            for (unsigned j = 0; j < bank.count; ++j) {
                const chronvs_phone_event_t *o = &bank.events[j];
                if (o->start < e->start || (o->start == e->start && j < i)) ++rank;
            }
            if (rank == index) {
                *event = *e;
                found = true;
            }
        }
    }
    portEXIT_CRITICAL(&lock);
    return found;
}

bool chronvs_phone_calendar_alert(chronvs_phone_event_t *event) {
    bool found = false;
    portENTER_CRITICAL(&lock);
    while (pending_count && !found) {
        const unsigned slot = find(pending[0]);
        if (slot < bank.count) {
            *event = bank.events[slot];
            found = true;
        } else {
            memmove(pending, pending + 1, --pending_count * sizeof(pending[0]));
        }
    }
    portEXIT_CRITICAL(&lock);
    return found;
}

void chronvs_phone_calendar_dismiss(int32_t id) {
    portENTER_CRITICAL(&lock);
    for (unsigned i = 0; i < pending_count; ++i) {
        if (pending[i] != id) continue;
        memmove(pending + i, pending + i + 1, (pending_count - i - 1) * sizeof(pending[0]));
        --pending_count;
        break;
    }
    portEXIT_CRITICAL(&lock);
}

bool chronvs_phone_calendar_local(uint32_t utc, bool all_day, chronvs_time_t *out) {
    const time_t seconds = utc;
    struct tm civil;
    /* Android stores all-day events at UTC midnight of their date. */
    if (!(all_day ? gmtime_r(&seconds, &civil) : localtime_r(&seconds, &civil)) ||
        civil.tm_year < 100 || civil.tm_year >= 200) return false;
    *out = (chronvs_time_t){
        .year = civil.tm_year - 100, .month = civil.tm_mon + 1, .day = civil.tm_mday,
        .hour = civil.tm_hour, .minute = civil.tm_min, .second = civil.tm_sec,
        .weekday = civil.tm_wday, .valid = true,
    };
    return true;
}
