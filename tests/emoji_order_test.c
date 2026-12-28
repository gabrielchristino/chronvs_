/* The emoji panel's order (c3/emoji_order.c) with the real set. */
#include <stdio.h>

#include "c3/emoji_font.h"
#include "c3/emoji_order.h"
#include "nvs.h"

unsigned char nvs_blob[2048];
size_t nvs_blob_size;
unsigned nvs_writes;
const lv_font_t lv_font_montserrat_12;

static int failures;
#define CHECK(x) do { if (!(x)) { printf("%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

static const struct { const char *alias; uint32_t code; } aliases[] = {
#include "c3/phone_emoji_aliases.inc"
};

static void check_complete(void) {
    static bool seen[CHRONVS_EMOJI_COUNT];
    memset(seen, 0, sizeof(seen));
    for (unsigned i = 0; i < CHRONVS_EMOJI_COUNT; ++i) {
        const unsigned index = chronvs_emoji_order_at(i);
        CHECK(index < CHRONVS_EMOJI_COUNT && !seen[index]);
        if (index < CHRONVS_EMOJI_COUNT) seen[index] = true;
    }
}

static void use(unsigned index) {
    chronvs_emoji_order_open();
    chronvs_emoji_order_use(index);
    chronvs_emoji_order_close();
}

int main(void) {
    for (unsigned i = 0; i < CHRONVS_EMOJI_COUNT; ++i) {
        CHECK(chronvs_emoji_index(chronvs_emoji_code(i)) == (int)i);
        CHECK(chronvs_emoji_picker_image(i) && chronvs_emoji_picker_image(i)->header.w == 28);
    }
    CHECK(chronvs_emoji_index('a') == -1 && chronvs_emoji_index(0x1FAFF) == -1);
    CHECK(!chronvs_emoji_code(CHRONVS_EMOJI_COUNT) && !chronvs_emoji_picker_image(CHRONVS_EMOJI_COUNT));
    for (size_t i = 0; i < sizeof(aliases) / sizeof(aliases[0]); ++i) {
        CHECK(chronvs_emoji_index(aliases[i].code) >= 0);
        CHECK(strlen(aliases[i].alias) <= 54); /* ALIAS_MAX */
    }

    /* Fresh watch: the set's order; looking without using writes nothing. */
    chronvs_emoji_order_open();
    CHECK(chronvs_emoji_order_at(0) == 0 && chronvs_emoji_order_at(307) == 307);
    CHECK(chronvs_emoji_order_at(CHRONVS_EMOJI_COUNT) == CHRONVS_EMOJI_COUNT);
    chronvs_emoji_order_close();
    CHECK(!nvs_writes);

    /* The grid stays still while open; the uses show at the next opening. */
    chronvs_emoji_order_open();
    chronvs_emoji_order_use(200);
    chronvs_emoji_order_use(5);
    chronvs_emoji_order_use(5);
    CHECK(chronvs_emoji_order_at(0) == 0);
    chronvs_emoji_order_close();
    CHECK(nvs_writes == 1 && nvs_blob_size == 4);
    chronvs_emoji_order_open();
    CHECK(chronvs_emoji_order_at(0) == 5 && chronvs_emoji_order_at(1) == 200 && chronvs_emoji_order_at(2) == 0);
    check_complete();
    chronvs_emoji_order_close();

    /* Using an old one again brings it to the top without growing the list. */
    use(200);
    CHECK(nvs_blob_size == 4);
    chronvs_emoji_order_open();
    CHECK(chronvs_emoji_order_at(0) == 200 && chronvs_emoji_order_at(1) == 5);
    chronvs_emoji_order_close();
    const unsigned writes = nvs_writes;
    use(200);
    CHECK(nvs_writes == writes);

    /* Every emoji used once. */
    for (unsigned i = 0; i < CHRONVS_EMOJI_COUNT; ++i) use(i);
    CHECK(nvs_blob_size == CHRONVS_EMOJI_COUNT * 2);
    chronvs_emoji_order_open();
    CHECK(chronvs_emoji_order_at(0) == CHRONVS_EMOJI_COUNT - 1 && chronvs_emoji_order_at(CHRONVS_EMOJI_COUNT - 1) == 0);
    check_complete();
    chronvs_emoji_order_close();

    /* Saved by another firmware: unknown and repeated emoji are skipped. */
    const uint16_t other[] = {0xFAFF, 0x2764, 0xF600, 0x2764, 0x2615};
    memcpy(nvs_blob, other, nvs_blob_size = sizeof(other));
    chronvs_emoji_order_open();
    CHECK(chronvs_emoji_code(chronvs_emoji_order_at(0)) == 0x2764);
    CHECK(chronvs_emoji_code(chronvs_emoji_order_at(1)) == 0x1F600);
    CHECK(chronvs_emoji_code(chronvs_emoji_order_at(2)) == 0x2615);
    check_complete();
    chronvs_emoji_order_close();

    if (!failures) puts("Emoji order tests passed");
    return failures != 0;
}
