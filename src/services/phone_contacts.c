#include "services/phone_contacts.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "esp_log.h"
#include "nvs.h"

static const char *TAG = "chronvs_contacts";
static const char *KEY = "contacts_v1";

typedef struct {
    uint8_t count, version, reserved[2];
    chronvs_phone_contact_t items[CHRONVS_PHONE_CONTACT_LIMIT];
} contact_bank_t;

static contact_bank_t bank;
static bool loaded;

static void load(void) {
    if (loaded) return;
    loaded = true;
    nvs_handle_t storage;
    size_t size = sizeof(bank);
    if (nvs_open("aion", NVS_READONLY, &storage) == ESP_OK) {
        if (nvs_get_blob(storage, KEY, &bank, &size) != ESP_OK || size != sizeof(bank) ||
            bank.version != 1 || bank.count > CHRONVS_PHONE_CONTACT_LIMIT)
            memset(&bank, 0, sizeof(bank));
        nvs_close(storage);
    }
    for (unsigned i = 0; i < bank.count; ++i) {
        bank.items[i].name[CHRONVS_PHONE_CONTACT_NAME_BYTES - 1] = '\0';
        bank.items[i].phone[CHRONVS_PHONE_CONTACT_PHONE_BYTES - 1] = '\0';
    }
}

static bool save(void) {
    bank.version = 1;
    nvs_handle_t storage;
    if (nvs_open("aion", NVS_READWRITE, &storage) != ESP_OK) return false;
    esp_err_t err = nvs_set_blob(storage, KEY, &bank, sizeof(bank));
    if (err == ESP_OK) err = nvs_commit(storage);
    nvs_close(storage);
    if (err != ESP_OK) ESP_LOGW(TAG, "Could not save contacts: %s", esp_err_to_name(err));
    return err == ESP_OK;
}

unsigned chronvs_phone_contacts_count(void) {
    load();
    return bank.count;
}

bool chronvs_phone_contacts_get(unsigned index, chronvs_phone_contact_t *contact) {
    load();
    if (index >= bank.count) return false;
    *contact = bank.items[index];
    return true;
}

bool chronvs_phone_contacts_add(const char *name, const char *phone) {
    load();
    if (bank.count >= CHRONVS_PHONE_CONTACT_LIMIT || !name[0] || strlen(name) >= CHRONVS_PHONE_CONTACT_NAME_BYTES ||
        !phone[0] || strlen(phone) >= CHRONVS_PHONE_CONTACT_PHONE_BYTES) return false;
    unsigned at = 0;
    while (at < bank.count && strcasecmp(bank.items[at].name, name) <= 0) ++at;
    memmove(bank.items + at + 1, bank.items + at, (bank.count - at) * sizeof(bank.items[0]));
    memset(&bank.items[at], 0, sizeof(bank.items[at]));
    snprintf(bank.items[at].name, sizeof(bank.items[at].name), "%s", name);
    snprintf(bank.items[at].phone, sizeof(bank.items[at].phone), "%s", phone);
    ++bank.count;
    ESP_LOGI(TAG, "Contact added (%u of %u)", (unsigned)bank.count, CHRONVS_PHONE_CONTACT_LIMIT);
    return save();
}

bool chronvs_phone_contacts_delete(unsigned index) {
    load();
    if (index >= bank.count) return false;
    memmove(bank.items + index, bank.items + index + 1, (bank.count - index - 1) * sizeof(bank.items[0]));
    --bank.count;
    memset(&bank.items[bank.count], 0, sizeof(bank.items[0]));
    ESP_LOGI(TAG, "Contact deleted (%u left)", (unsigned)bank.count);
    return save();
}

bool chronvs_phone_contacts_replace(const chronvs_phone_contact_t *contacts, unsigned count) {
    load();
    if (count > CHRONVS_PHONE_CONTACT_LIMIT) count = CHRONVS_PHONE_CONTACT_LIMIT;
    memset(&bank, 0, sizeof(bank));
    for (unsigned i = 0; i < count; ++i) {
        const chronvs_phone_contact_t *contact = &contacts[i];
        if (!contact->name[0] || !contact->phone[0]) continue;
        unsigned at = 0;
        while (at < bank.count && strcasecmp(bank.items[at].name, contact->name) <= 0) ++at;
        memmove(bank.items + at + 1, bank.items + at, (bank.count - at) * sizeof(bank.items[0]));
        bank.items[at] = *contact;
        bank.items[at].name[sizeof(bank.items[at].name) - 1] = '\0';
        bank.items[at].phone[sizeof(bank.items[at].phone) - 1] = '\0';
        ++bank.count;
    }
    ESP_LOGI(TAG, "Contacts replaced from the phone (%u)", (unsigned)bank.count);
    return save();
}
