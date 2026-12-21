#pragma once

#include <stdbool.h>
#include "lvgl.h"

/* The C3 text composer: title, "n / limit" counter, text box, multi-tap
 * keyboard (letters, symbols) and the paged emoji panel, built inside page.
 * Only one composer exists at a time; it keeps its draft across screens
 * until Notas or Lembretes type in the shared editor, then starts blank.
 *
 * OK with blank text shows empty. Otherwise on_submit(text) runs; it returns
 * NULL when the text was taken (it may delete page) or a short message to show
 * while editing goes on. A right swipe first closes the emoji panel, then
 * calls on_back. limit counts characters, emoji included (0: 120). The page
 * owner deletes page; the composer forgets its objects with it. */
void chronvs_text_composer_create(lv_obj_t *page, const char *title, unsigned limit,
                                  const char *empty, const char *(*on_submit)(const char *text),
                                  void (*on_back)(void));
/* Replaces the draft; call before create to start from this text. */
void chronvs_text_composer_load(const char *text);
/* Expires a pending multi-tap letter; call periodically while shown. */
void chronvs_text_composer_poll(void);
/* Closes the emoji panel if open; true when it was. */
bool chronvs_text_composer_close_emoji(void);
