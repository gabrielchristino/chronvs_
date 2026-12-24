#pragma once

#include <stdbool.h>
#include <stdint.h>

#define CHRONVS_PHONE_NOTIFICATION_LIMIT 10

typedef struct {
    int32_t id;
    char source[49];
    char title[97];
    char body[257];
    uint8_t reply;   /* Gadgetbridge reports that the phone accepts a reply. */
    uint8_t unread;  /* Set on arrival, cleared when seen on the watch. */
    uint8_t hour, minute; /* Local arrival time; hour 255 when unknown. */
    uint8_t dismissed; /* Cleared on the phone: kept on the watch until deleted here. */
    uint8_t replied;   /* A reply already used this notification's phone action. */
} chronvs_phone_notification_t;

/* Entries live in RTC memory, newest first. They survive deep sleep (the link modes and
 * the sleep schedule) and are lost on any other restart. Call init once at
 * boot, before Bluetooth, and keep just before deep sleep. */
void chronvs_phone_notifications_init(void);
void chronvs_phone_notifications_keep(void);
/* Any task. */
void chronvs_phone_notifications_put(const chronvs_phone_notification_t *message);
/* notify~: replaces the text of a known notification, keeping its order. */
void chronvs_phone_notifications_update(const chronvs_phone_notification_t *message);
/* notify-: the phone cleared it. The watch keeps it, read, still answerable. */
void chronvs_phone_notifications_remove(int32_t id);
/* The user deleted it on the watch. */
void chronvs_phone_notifications_delete(int32_t id);
/* Gadgetbridge accepts one reply per notification, even after the phone
 * cleared it. Returns the id to answer `id` through: itself while unused,
 * else the newest unused notification of the same conversation (source and
 * title), else -1 when no reply can be sent. */
int32_t chronvs_phone_notifications_reply_target(int32_t id);
/* Call once the reply through `id` is queued. */
void chronvs_phone_notifications_mark_replied(int32_t id);
/* Increments on every change, so screens know when to rebuild. */
uint32_t chronvs_phone_notifications_revision(void);
/* Copies a notification by id; false when it is not kept. */
bool chronvs_phone_notifications_get(int32_t id, chronvs_phone_notification_t *message);
/* Newest-first ids, optionally only unread ones; returns how many were written. */
unsigned chronvs_phone_notifications_ids(int32_t *ids, unsigned capacity, bool unread_only);
unsigned chronvs_phone_notifications_unread(void);
/* Opened on the watch: clears the unread mark. */
void chronvs_phone_notifications_mark_read(int32_t id);
/* Counts new arrivals (not updates), so the UI can announce each burst once. */
uint32_t chronvs_phone_notifications_arrivals(int32_t *latest_id);
