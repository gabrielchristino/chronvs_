#include "services/Notas_service.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nvs.h"
#include "esp_heap_caps.h"

/* Notes are not DMA data. Keep their cache out of the internal DMA heap,
 * and allocate it only when Notas is first opened, not before board boot. */
static Notas_note_t *notes;
static nvs_handle_t storage;
static bool initialized;
static uint32_t revision;

bool chronvs_Notas_init(void) {
    if (initialized) return true;
    if (!notes) notes = heap_caps_calloc(Notas_NOTE_LIMIT, sizeof(*notes),
                                        MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!notes) return false;
    if (nvs_open("mnemo", NVS_READWRITE, &storage) != ESP_OK) return false;
    for (unsigned i = 0; i < Notas_NOTE_LIMIT; ++i) {
        char key[16]; snprintf(key, sizeof(key), "note%u_v1", i);
        size_t size = sizeof(notes[i]);
        if (nvs_get_blob(storage, key, &notes[i], &size) != ESP_OK ||
            size != sizeof(notes[i]) || !Notas_text_valid(notes[i].text, sizeof(notes[i].text)))
            memset(&notes[i], 0, sizeof(notes[i]));
        if (notes[i].revision > revision) revision = notes[i].revision;
    }
    initialized = true;
    return true;
}
const Notas_note_t *chronvs_Notas_get(unsigned slot) {
    return initialized && slot < Notas_NOTE_LIMIT && notes[slot].text[0] ? &notes[slot] : NULL;
}
int chronvs_Notas_free_slot(void) {
    if (!initialized) return -1;
    for (unsigned i = 0; i < Notas_NOTE_LIMIT; ++i) if (!notes[i].text[0]) return (int)i;
    return -1;
}
/* One slot straight from NVS, for the phone sync before Notas was opened. */
static bool read_stored(nvs_handle_t handle, unsigned slot, Notas_note_t *out) {
    char key[16]; snprintf(key, sizeof(key), "note%u_v1", slot);
    size_t size = sizeof(*out);
    const esp_err_t err = nvs_get_blob(handle, key, out, &size);
    if (err == ESP_OK && size == sizeof(*out) && Notas_text_valid(out->text, sizeof(out->text))) return true;
    memset(out, 0, sizeof(*out));
    return err == ESP_OK || err == ESP_ERR_NVS_NOT_FOUND;
}

bool chronvs_Notas_read(unsigned slot, Notas_note_t *out) {
    if (slot >= Notas_NOTE_LIMIT) return false;
    if (initialized) { *out = notes[slot]; return true; }
    nvs_handle_t handle;
    const esp_err_t err = nvs_open("mnemo", NVS_READONLY, &handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) { memset(out, 0, sizeof(*out)); return true; }
    if (err != ESP_OK) return false;
    const bool ok = read_stored(handle, slot, out);
    nvs_close(handle);
    return ok;
}

bool chronvs_Notas_revisions(uint32_t revisions[Notas_NOTE_LIMIT]) {
    if (initialized) {
        for (unsigned i = 0; i < Notas_NOTE_LIMIT; ++i) revisions[i] = notes[i].text[0] ? notes[i].revision : 0;
        return true;
    }
    Notas_note_t *note = heap_caps_malloc(sizeof(*note), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!note) return false;
    bool ok = true;
    for (unsigned i = 0; ok && i < Notas_NOTE_LIMIT; ++i) {
        ok = chronvs_Notas_read(i, note);
        revisions[i] = ok && note->text[0] ? note->revision : 0;
        if (revisions[i] > revision) revision = revisions[i];
    }
    free(note);
    return ok;
}

bool chronvs_Notas_save(unsigned slot, const char *text) {
    if (slot >= Notas_NOTE_LIMIT || !Notas_text_valid(text, Notas_TEXT_BYTES)) return false;
    if (!initialized) {
        /* Phone sync with Notas never opened: no cache, the revision comes
         * from the stored notes. */
        uint32_t revisions[Notas_NOTE_LIMIT];
        if (!chronvs_Notas_revisions(revisions)) return false;
        Notas_note_t *next = heap_caps_calloc(1, sizeof(*next), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        if (!next) return false;
        next->revision = revision + 1;
        strcpy(next->text, text);
        nvs_handle_t handle;
        char key[16]; snprintf(key, sizeof(key), "note%u_v1", slot);
        bool ok = nvs_open("mnemo", NVS_READWRITE, &handle) == ESP_OK;
        if (ok) {
            ok = nvs_set_blob(handle, key, next, sizeof(*next)) == ESP_OK && nvs_commit(handle) == ESP_OK;
            nvs_close(handle);
        }
        if (ok) revision = next->revision;
        free(next);
        return ok;
    }
    if (!strcmp(notes[slot].text, text)) return true;
    Notas_note_t next = { .revision = revision + 1 };
    strcpy(next.text, text);
    char key[16]; snprintf(key, sizeof(key), "note%u_v1", slot);
    if (nvs_set_blob(storage, key, &next, sizeof(next)) != ESP_OK ||
        nvs_commit(storage) != ESP_OK) return false;
    notes[slot] = next; revision = next.revision;
    return true;
}

uint32_t chronvs_Notas_latest_revision(void) { return revision; }
