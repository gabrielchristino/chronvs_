#pragma once

#include <stddef.h>

/* Gadgetbridge's Bangle.js support never sends emoji: with "Text as Bitmaps"
 * off, EmojiConverter turns them into ASCII emoticons (❤ -> "<3", 😉 -> ";-)")
 * and everything else into ":alias:" (🍔 -> ":hamburger:"). This restores
 * those forms as UTF-8 emoji in place, for the aliases and emoticons the
 * watch can draw; unknown ":words:" stay as text. Truncates on a whole
 * UTF-8 character if the result would not fit `capacity` bytes. */
void chronvs_phone_emoji_restore(char *text, size_t capacity);
