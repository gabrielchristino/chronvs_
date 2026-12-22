#pragma once

#include <stdbool.h>

/* SMS contacts created on the watch (compact C3). Main task only; the list
 * is loaded from NVS on first use and saved on every change. */
#define CHRONVS_PHONE_CONTACT_LIMIT 10
#define CHRONVS_PHONE_CONTACT_NAME_BYTES 64  /* UTF-8, emoji included. */
#define CHRONVS_PHONE_CONTACT_PHONE_BYTES 20 /* Digits and a leading '+'. */

typedef struct {
    char name[CHRONVS_PHONE_CONTACT_NAME_BYTES];
    char phone[CHRONVS_PHONE_CONTACT_PHONE_BYTES];
} chronvs_phone_contact_t;

unsigned chronvs_phone_contacts_count(void);
/* Copies contact index (alphabetical order); false when out of range. */
bool chronvs_phone_contacts_get(unsigned index, chronvs_phone_contact_t *contact);
/* Kept sorted by name. False when full, invalid or not saved. */
bool chronvs_phone_contacts_add(const char *name, const char *phone);
/* Removes contact index and saves; false when out of range or not saved. */
bool chronvs_phone_contacts_delete(unsigned index);
/* The phone's list (Gadgetbridge contacts screen) replaces the watch's. */
bool chronvs_phone_contacts_replace(const chronvs_phone_contact_t *contacts, unsigned count);
