#pragma once
#include "core/Notas_text.h"

/* Notes of the Notas app: 12 slots in NVS namespace "mnemo" (kept for
 * existing data), keys note0_v1..note11_v1. Main task only. */
#define Notas_NOTE_LIMIT 12
/* revision orders the list by last edit; the first line is the title. */
typedef struct {
    uint32_t revision;
    char text[Notas_TEXT_BYTES];
} Notas_note_t;

/* Allocates the cache in internal RAM and loads the notes, on first use of
 * the app (about 12 KB that boot does not reserve). False if either fails. */
bool chronvs_Notas_init(void);
/* Note in a slot, or NULL when empty or not initialized. */
const Notas_note_t *chronvs_Notas_get(unsigned slot);
/* First empty slot, or -1 when all 12 are used or not initialized. */
int chronvs_Notas_free_slot(void);
/* Empty text removes the note. Failed writes preserve the in-memory note. */
bool chronvs_Notas_save(unsigned slot, const char *text);
