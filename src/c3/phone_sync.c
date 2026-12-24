/* Phone sync runtime. The Bluetooth task parses lines into the inbox; the
 * main task applies them (NVS, LVGL) and leaves answers in the outbox, which
 * the Bluetooth task writes during the session. Large buffers (a note is up
 * to 1 KB of text) are allocated only while a line is in flight. */
#include "c3/phone_sync.h"
#include "c3/sleep_schedule.h"

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "c3/phone_protocol.h"
#include "c3/phone_shot.h"
#include "c3/phone_sync_protocol.h"
#include "core/app_manager.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "services/Relogio_service.h"
#include "services/watch_face.h"
#include "ui/system_ui.h"

static const char *TAG = "chronvs_sync";
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;

static struct {
    chronvs_phone_contact_t *contacts;
    unsigned contact_count;
    chronvs_sync_config_t config;
    bool config_ready;
    uint16_t note_gets;  /* Bit per slot. */
    char *note_put;      /* Text of note_put_slot, or NULL. */
    unsigned note_put_slot;
} inbox;

static struct {
    char *note;          /* chronvs-note answer, or NULL. */
    char *reminders;     /* chronvs-reminders, or NULL when sent. */
    char *alarms;        /* chronvs-alarms, or NULL when sent. */
    char notes[112];     /* chronvs-notes revisions, "" when sent. */
    char config[128];    /* chronvs-cfg, "" when sent. */
} outbox;

static atomic_bool announce; /* Hello seen: send revisions and settings. */
static bool fork_known;
static uint32_t sent_revision;
static uint32_t sent_reminders;
static bool reminders_sent_once;
static uint32_t sent_alarms;
static uint32_t sent_settings, sent_sleep;
static uint16_t note_gets;
static char *deferred_put; /* Waits while Notas is on screen. */
static unsigned deferred_slot;

static void *take_internal(size_t size) {
    return heap_caps_malloc(size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
}

bool chronvs_phone_sync_receive(const char *line) {
    switch (chronvs_phone_sync_kind(line)) {
        case CHRONVS_SYNC_LINE_NONE:
            return false;
        case CHRONVS_SYNC_LINE_SHOT:
            chronvs_phone_shot_request();
            return true;
        case CHRONVS_SYNC_LINE_CONTACTS: {
            chronvs_phone_contact_t *contacts =
                take_internal(sizeof(*contacts) * CHRONVS_PHONE_CONTACT_LIMIT);
            unsigned count = 0;
            if (!contacts || !chronvs_phone_sync_parse_contacts(line, contacts, &count)) {
                free(contacts);
                ESP_LOGW(TAG, "Contacts not accepted");
                return true;
            }
            portENTER_CRITICAL(&lock);
            chronvs_phone_contact_t *old = inbox.contacts;
            inbox.contacts = contacts;
            inbox.contact_count = count;
            portEXIT_CRITICAL(&lock);
            free(old);
            return true;
        }
        case CHRONVS_SYNC_LINE_CONFIG: {
            chronvs_sync_config_t config;
            if (!chronvs_phone_sync_parse_config(line, &config)) return true;
            portENTER_CRITICAL(&lock);
            inbox.config = config;
            inbox.config_ready = true;
            portEXIT_CRITICAL(&lock);
            return true;
        }
        case CHRONVS_SYNC_LINE_FACE: {
            char *spec = take_internal(CHRONVS_FACE_SPEC);
            char name[CHRONVS_FACE_NAME];
            uint32_t background;
            if (spec && chronvs_phone_sync_parse_face(line, name, sizeof(name), &background, spec,
                                                      CHRONVS_FACE_SPEC))
                chronvs_watch_face_receive(name, background, spec);
            else ESP_LOGW(TAG, "Watch face not accepted");
            free(spec);
            return true;
        }
        case CHRONVS_SYNC_LINE_NOTE_GET: {
            unsigned slot;
            if (!chronvs_phone_sync_parse_note(line, &slot, NULL, 0)) return true;
            portENTER_CRITICAL(&lock);
            inbox.note_gets |= (uint16_t)(1u << slot);
            portEXIT_CRITICAL(&lock);
            return true;
        }
        case CHRONVS_SYNC_LINE_NOTE_PUT: {
            char *text = take_internal(Notas_TEXT_BYTES);
            unsigned slot;
            if (!text || !chronvs_phone_sync_parse_note(line, &slot, text, Notas_TEXT_BYTES)) {
                free(text);
                return true;
            }
            /* One note at a time: the fork sends the next one after the
             * revisions that answer this one, and resends if it got none. */
            portENTER_CRITICAL(&lock);
            const bool free_slot = !inbox.note_put;
            if (free_slot) {
                inbox.note_put = text;
                inbox.note_put_slot = slot;
            }
            portEXIT_CRITICAL(&lock);
            if (!free_slot) free(text);
            return true;
        }
    }
    return false;
}

void chronvs_phone_sync_connected(void) { announce = true; }

bool chronvs_phone_sync_send(uint16_t connection, chronvs_phone_sync_write_t write) {
    char line[sizeof(outbox.notes)];
    portENTER_CRITICAL(&lock);
    char *note = outbox.note;
    outbox.note = NULL;
    portEXIT_CRITICAL(&lock);
    if (note) {
        const bool sent = write(connection, note);
        if (sent) free(note);
        else {
            portENTER_CRITICAL(&lock);
            const bool keep = !outbox.note;
            if (keep) outbox.note = note;
            portEXIT_CRITICAL(&lock);
            if (!keep) free(note);
            return false;
        }
    }
    portENTER_CRITICAL(&lock);
    char *reminders = outbox.reminders;
    outbox.reminders = NULL;
    portEXIT_CRITICAL(&lock);
    if (reminders) {
        if (write(connection, reminders)) free(reminders);
        else {
            portENTER_CRITICAL(&lock);
            const bool keep = !outbox.reminders;
            if (keep) outbox.reminders = reminders;
            portEXIT_CRITICAL(&lock);
            if (!keep) free(reminders);
            return false;
        }
    }
    portENTER_CRITICAL(&lock);
    char *alarms = outbox.alarms;
    outbox.alarms = NULL;
    portEXIT_CRITICAL(&lock);
    if (alarms) {
        if (write(connection, alarms)) free(alarms);
        else {
            portENTER_CRITICAL(&lock);
            const bool keep = !outbox.alarms;
            if (keep) outbox.alarms = alarms;
            portEXIT_CRITICAL(&lock);
            if (!keep) free(alarms);
            return false;
        }
    }
    char *const fields[] = {outbox.notes, outbox.config};
    for (unsigned i = 0; i < 2; ++i) {
        portENTER_CRITICAL(&lock);
        strcpy(line, fields[i]);
        fields[i][0] = '\0';
        portEXIT_CRITICAL(&lock);
        if (line[0] && !write(connection, line)) {
            portENTER_CRITICAL(&lock);
            if (!fields[i][0]) strcpy(fields[i], line);
            portEXIT_CRITICAL(&lock);
            return false;
        }
    }
    return chronvs_phone_shot_send(connection, write);
}

/* The watch's reminders, for the fork's copy in the phone calendar. */
static void prepare_reminders(void) {
    chronvs_phone_reminder_t items[CHRONVS_REMINDER_LIMIT];
    unsigned count = 0;
    for (unsigned i = 0; i < CHRONVS_REMINDER_LIMIT; ++i) {
        const chronvs_reminder_t *r = chronvs_reminder_get(i);
        if (!r) continue;
        items[count++] = (chronvs_phone_reminder_t){r->year, r->month, r->day, r->hour, r->minute, r->done,
                                                    r->title};
    }
    char *line = take_internal(CHRONVS_PHONE_REMINDERS_LINE_BYTES);
    if (!line || !chronvs_phone_reminders_text(line, CHRONVS_PHONE_REMINDERS_LINE_BYTES, items, count)) {
        ESP_LOGW(TAG, "Reminders not prepared for the phone");
        free(line);
        return;
    }
    portENTER_CRITICAL(&lock);
    char *old = outbox.reminders;
    outbox.reminders = line;
    portEXIT_CRITICAL(&lock);
    free(old);
}

/* The watch's own alarms (not the ones from the phone), and a signature
 * of them: there is no revision counter for the local bank. */
static uint32_t local_alarms(chronvs_phone_watch_alarm_t *items, unsigned *count) {
    uint32_t hash = 2166136261u;
    *count = 0;
    for (unsigned i = 0; i < CHRONVS_LOCAL_ALARM_LIMIT; ++i) {
        const chronvs_alarm_t *a = chronvs_alarm_get(i);
        if (!a) continue;
        items[(*count)++] = (chronvs_phone_watch_alarm_t){a->hour, a->minute, a->days};
        const uint32_t value = (uint32_t)a->hour << 16 | (uint32_t)a->minute << 8 | a->days;
        hash = (hash ^ value ^ (i << 24)) * 16777619u;
    }
    return hash;
}

static void prepare_alarms(const chronvs_phone_watch_alarm_t *items, unsigned count) {
    char *line = take_internal(CHRONVS_PHONE_ALARMS_LINE_BYTES);
    if (!line || !chronvs_phone_alarms_text(line, CHRONVS_PHONE_ALARMS_LINE_BYTES, items, count)) {
        ESP_LOGW(TAG, "Alarms not prepared for the phone");
        free(line);
        return;
    }
    portENTER_CRITICAL(&lock);
    char *old = outbox.alarms;
    outbox.alarms = line;
    portEXIT_CRITICAL(&lock);
    free(old);
}

static void save_note(unsigned slot, char *text) {
    if (!chronvs_Notas_save(slot, text)) ESP_LOGW(TAG, "Note from the phone not saved");
    else ESP_LOGI(TAG, "Note %u saved from the phone", slot);
    free(text);
}

static void prepare_note(void) {
    if (!note_gets) return;
    portENTER_CRITICAL(&lock);
    const bool busy = outbox.note != NULL;
    portEXIT_CRITICAL(&lock);
    if (busy) return;
    unsigned slot = 0;
    while (!(note_gets & (1u << slot))) ++slot;
    note_gets &= (uint16_t)~(1u << slot);
    Notas_note_t *note = take_internal(sizeof(*note));
    char *line = note ? take_internal(CHRONVS_PHONE_NOTE_LINE_BYTES) : NULL;
    if (line && chronvs_Notas_read(slot, note) &&
        chronvs_phone_note_text(line, CHRONVS_PHONE_NOTE_LINE_BYTES, slot,
                                note->text[0] ? note->revision : 0, note->text)) {
        portENTER_CRITICAL(&lock);
        outbox.note = line;
        portEXIT_CRITICAL(&lock);
        line = NULL;
    } else ESP_LOGW(TAG, "Note %u not prepared for the phone", slot);
    free(line);
    free(note);
}

void chronvs_phone_sync_poll(void) {
    chronvs_phone_shot_poll();
    portENTER_CRITICAL(&lock);
    chronvs_phone_contact_t *contacts = inbox.contacts;
    const unsigned contact_count = inbox.contact_count;
    const chronvs_sync_config_t config = inbox.config;
    const bool config_ready = inbox.config_ready;
    char *put = inbox.note_put;
    const unsigned put_slot = inbox.note_put_slot;
    note_gets |= inbox.note_gets;
    inbox.contacts = NULL;
    inbox.config_ready = false;
    inbox.note_put = NULL;
    inbox.note_gets = 0;
    portEXIT_CRITICAL(&lock);

    if (contacts) {
        if (!chronvs_phone_contacts_replace(contacts, contact_count)) ESP_LOGW(TAG, "Contacts not saved");
        free(contacts);
    }
    if (config_ready) {
        chronvs_system_ui_apply_settings(config.light, config.power);
        chronvs_sleep_plan_t sleep = chronvs_sleep_get();
        if (config.sleep >= 0) sleep.enabled = config.sleep;
        if (config.sleep_from >= 0) sleep.start = (uint16_t)config.sleep_from;
        if (config.sleep_to >= 0) sleep.end = (uint16_t)config.sleep_to;
        if (sleep.enabled && sleep.start == sleep.end) sleep.enabled = false;
        if (!chronvs_sleep_set(&sleep)) ESP_LOGW(TAG, "Sleep schedule from the phone not saved");
        if (config.link >= 0) chronvs_link_mode_set((chronvs_link_mode_t)config.link);
        uint8_t light, power;
        sent_settings = chronvs_system_ui_settings(&light, &power);
        sent_sleep = chronvs_sleep_serial();
    }
    if (put) {
        free(deferred_put);
        deferred_put = put;
        deferred_slot = put_slot;
    }
    /* The open Notas editor would overwrite a note saved under it. */
    const char *active = chronvs_app_active_id();
    if (deferred_put && !(active && !strcmp(active, "Notas"))) {
        save_note(deferred_slot, deferred_put);
        deferred_put = NULL;
    }

    const bool hello = atomic_exchange(&announce, false);
    if (hello) fork_known = true;
    if (!fork_known) return;
    prepare_note();

    if (hello || chronvs_Notas_latest_revision() != sent_revision) {
        uint32_t revisions[Notas_NOTE_LIMIT];
        char line[sizeof(outbox.notes)];
        if (chronvs_Notas_revisions(revisions) &&
            chronvs_phone_sync_notes_text(line, sizeof(line), revisions)) {
            portENTER_CRITICAL(&lock);
            strcpy(outbox.notes, line);
            portEXIT_CRITICAL(&lock);
        }
        sent_revision = chronvs_Notas_latest_revision();
    }
    if (hello || !reminders_sent_once || chronvs_reminder_revision() != sent_reminders) {
        sent_reminders = chronvs_reminder_revision();
        reminders_sent_once = true;
        prepare_reminders();
    }
    {
        chronvs_phone_watch_alarm_t items[CHRONVS_LOCAL_ALARM_LIMIT];
        unsigned count;
        const uint32_t signature = local_alarms(items, &count);
        if (hello || signature != sent_alarms) {
            sent_alarms = signature;
            prepare_alarms(items, count);
        }
    }
    uint8_t light, power;
    const uint32_t settings = chronvs_system_ui_settings(&light, &power);
    if (hello || settings != sent_settings || chronvs_sleep_serial() != sent_sleep) {
        const chronvs_sleep_plan_t sleep = chronvs_sleep_get();
        char line[sizeof(outbox.config)];
        snprintf(line, sizeof(line),
                 "{\"t\":\"chronvs-cfg\",\"light\":%u,\"power\":%u,\"sleep\":%u,\"sleep_from\":%u,\"sleep_to\":%u,"
                 "\"link\":%u}\r\n",
                 light, power, sleep.enabled, sleep.start, sleep.end, (unsigned)chronvs_link_mode());
        sent_sleep = chronvs_sleep_serial();
        portENTER_CRITICAL(&lock);
        strcpy(outbox.config, line);
        portEXIT_CRITICAL(&lock);
        sent_settings = settings;
    }
}
