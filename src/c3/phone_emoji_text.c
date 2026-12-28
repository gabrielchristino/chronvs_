#include "c3/phone_emoji_text.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/* The names Gadgetbridge sends (android-emojify 1.9.7), plus common gemoji
 * spellings. Generated with the glyphs by scripts/generate_emoji_font.py. */
static const struct { const char *alias; uint32_t code; } aliases[] = {
#include "c3/phone_emoji_aliases.inc"
};
#define ALIAS_MAX 54 /* The longest name; longer ones cannot match. */

/* EmojiConverter's simple table, reversed to emoji the watch has. Longest
 * first, so "O:-)" wins over ":-)". Shared forms pick one face. */
static const struct { const char *ascii; uint32_t code; } emoticons[] = {
    {"O:-)", 0x1F607}, {":-D", 0x1F600}, {":'D", 0x1F602}, {"X-D", 0x1F923},
    {";-)", 0x1F609}, {":-)", 0x1F60A}, {":-p", 0x1F60B}, {"B-)", 0x1F60E},
    {";-*", 0x1F618}, {":-*", 0x1F618}, {":-@", 0x1F621}, {":'(", 0x1F622},
    {":-O", 0x1F62E}, {":-/", 0x1F615}, {":-S", 0x1F61E}, {":-P", 0x1F61B},
    {";-P", 0x1F61C}, {":-(", 0x2639}, {"(-:", 0x1F643}, {"<-@", 0x1F448}, {"@->", 0x1F449},
    {"<3", 0x2764}, {":*", 0x1F618}, {":)", 0x1F642},
};

static bool alias_char(char c) {
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '+' || c == '-';
}

static size_t utf8(uint32_t code, char *out) {
    if (code < 0x10000) {
        out[0] = (char)(0xE0 | (code >> 12));
        out[1] = (char)(0x80 | ((code >> 6) & 0x3F));
        out[2] = (char)(0x80 | (code & 0x3F));
        return 3;
    }
    out[0] = (char)(0xF0 | (code >> 18));
    out[1] = (char)(0x80 | ((code >> 12) & 0x3F));
    out[2] = (char)(0x80 | ((code >> 6) & 0x3F));
    out[3] = (char)(0x80 | (code & 0x3F));
    return 4;
}

/* Emoji at `p`: its code and the length of the matched text, or 0. */
static uint32_t match(const char *p, size_t *length) {
    if (*p == ':') {
        size_t n = 1;
        while (n <= ALIAS_MAX && alias_char(p[n])) ++n;
        if (n > 1 && p[n] == ':') {
            for (size_t i = 0; i < sizeof(aliases) / sizeof(aliases[0]); ++i) {
                if (strlen(aliases[i].alias) == n - 1 && !strncmp(p + 1, aliases[i].alias, n - 1)) {
                    *length = n + 1;
                    return aliases[i].code;
                }
            }
        }
    }
    for (size_t i = 0; i < sizeof(emoticons) / sizeof(emoticons[0]); ++i) {
        const size_t n = strlen(emoticons[i].ascii);
        if (strncmp(p, emoticons[i].ascii, n)) continue;
        /* "<30" is a comparison, not a heart. */
        if (emoticons[i].code == 0x2764 && p[n] >= '0' && p[n] <= '9') continue;
        *length = n;
        return emoticons[i].code;
    }
    return 0;
}

void chronvs_phone_emoji_restore(char *text, size_t capacity) {
    /* In place, without a buffer: the BLE window needs every byte of
     * internal RAM (a 512-byte static buffer made its allocations fail). */
    if (!capacity) return;
    size_t size = strnlen(text, capacity - 1);
    text[size] = '\0';
    for (size_t at = 0; at < size;) {
        size_t length = 0;
        const uint32_t code = match(text + at, &length);
        if (!code) {
            const unsigned char c = (unsigned char)text[at];
            at += c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
            continue;
        }
        char piece[4];
        const size_t n = utf8(code, piece);
        if (size - length + n > capacity - 1) {
            /* No room to grow: drop whole characters from the end first. */
            size_t cut = capacity - 1 - n + length;
            while (cut > at + length && ((unsigned char)text[cut] & 0xC0) == 0x80) --cut;
            if (cut < at + length) { text[at] = '\0'; return; }
            size = cut;
            text[size] = '\0';
        }
        memmove(text + at + n, text + at + length, size - at - length + 1);
        memcpy(text + at, piece, n);
        size = size - length + n;
        at += n;
    }
}
