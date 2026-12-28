/* Host test for the compact C3 Gadgetbridge (Bangle.js) protocol parsers. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "c3/phone_emoji_text.h"
#include "c3/phone_features.h"
#include "c3/phone_log_protocol.h"
#include "c3/phone_notification_protocol.h"
#include "c3/phone_ota_protocol.h"
#include "c3/phone_photo_protocol.h"
#include "c3/phone_protocol.h"
#include "c3/phone_sync_protocol.h"
#include "c3/phone_time.h"

static int failures;
#define CHECK(condition) do { if (!(condition)) { \
    printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (0)

static chronvs_phone_rx_t rx;

/* Feeds a raw stream in BLE-sized chunks and returns the last complete line. */
static const char *feed(const char *stream) {
    static char last[4096];
    last[0] = '\0';
    for (const char *p = stream; *p; ++p) {
        const char *line = chronvs_phone_feed(&rx, (uint8_t)*p);
        if (line) snprintf(last, sizeof(last), "%s", line);
    }
    return last;
}

static bool feature(const char *line, chronvs_phone_feature_t *out) {
    memset(out, 0x5a, sizeof(*out));
    return chronvs_phone_feature_parse(line, out);
}

static void test_framing_and_time(void) {
    CHECK(!strcmp(feed("\x10GB({\"t\":\"notify-\",\"id\":1})\r\n"), "GB({\"t\":\"notify-\",\"id\":1})"));
    int64_t seconds = 0;
    CHECK(chronvs_phone_parse_time(feed("\x10setTime(1766000000);E.setTimeZone(-3.0);\n"), &seconds));
    CHECK(seconds == 1766000000);
    CHECK(!chronvs_phone_parse_time("setTime(12);", &seconds));
    char big[5000];
    memset(big, 'a', sizeof(big) - 2);
    big[sizeof(big) - 2] = '\n';
    big[sizeof(big) - 1] = '\0';
    CHECK(!strcmp(feed(big), ""));
    CHECK(!strcmp(feed("ok\n"), "ok"));
}

static void test_notifications(void) {
    chronvs_phone_notification_t message;
    CHECK(chronvs_phone_parse_notification(
        "GB({\"t\":\"notify\",\"id\":42,\"src\":\"WhatsApp\",\"title\":\"Ana\",\"body\":\"Ol\\u00e1\","
        "\"actions\":[{\"id\":1}]})", &message) == CHRONVS_NOTIFICATION_PUT);
    CHECK(message.id == 42 && !strcmp(message.source, "WhatsApp") && !strcmp(message.title, "Ana"));
    CHECK(!strcmp(message.body, "Ol\xc3\xa1"));
    CHECK(chronvs_phone_parse_notification("GB({\"t\":\"notify-\",\"id\":42})", &message) ==
          CHRONVS_NOTIFICATION_REMOVE && message.id == 42);
    CHECK(chronvs_phone_parse_notification("GB({\"t\":\"calendar\",\"id\":1})", &message) ==
          CHRONVS_NOTIFICATION_IGNORED);
    CHECK(!message.reply);
    CHECK(chronvs_phone_parse_notification(
        "GB({\"t\":\"notify\",\"id\":7,\"src\":\"WhatsApp\",\"sender\":\"Bia\",\"body\":\"Oi\",\"reply\":true})",
        &message) == CHRONVS_NOTIFICATION_PUT);
    CHECK(message.reply && !strcmp(message.title, "Bia"));
    CHECK(chronvs_phone_parse_notification(
        "GB({\"t\":\"notify\",\"id\":8,\"src\":\"ntfy\",\"title\":\"Chronvs teste\",\"body\":\"Teste\"})",
        &message) == CHRONVS_NOTIFICATION_PUT && !message.reply);
    CHECK(chronvs_phone_parse_notification("GB({\"t\":\"notify~\",\"id\":7,\"body\":\"Novo\"})", &message) ==
          CHRONVS_NOTIFICATION_UPDATE && message.id == 7 && !strcmp(message.body, "Novo"));
}

static void test_reply(void) {
    char line[640];
    size_t length = chronvs_phone_reply_text(line, sizeof(line), 7, "Ol\xc3\xa1 \"a\"\\ \xf0\x9f\x98\x80");
    CHECK(length == strlen(line));
    CHECK(!strcmp(line, "{\"t\":\"notify\",\"id\":7,\"n\":\"REPLY\",\"msg\":\"Ol\\u00e1 \\\"a\\\"\\\\ \\ud83d\\ude00\"}\r\n"));
    CHECK(chronvs_phone_reply_text(line, sizeof(line), -12, "") > 0);
    CHECK(!strcmp(line, "{\"t\":\"notify\",\"id\":-12,\"n\":\"REPLY\",\"msg\":\"\"}\r\n"));
    char small[50];
    CHECK(chronvs_phone_reply_text(small, sizeof(small), 7, "texto longo demais para caber") == 0);
    char big[200];
    memset(big, 'x', 160);
    big[160] = 0;
    CHECK(chronvs_phone_reply_text(line, sizeof(line), 1, big) > 160);
    /* The longest reply: 120 emoji, each escaped as a surrogate pair. */
    static char emoji[121 * 4], widest[CHRONVS_PHONE_REPLY_LINE_BYTES];
    for (unsigned i = 0; i < 120; ++i) memcpy(emoji + i * 4, "\xf0\x9f\x98\x80", 4);
    emoji[480] = 0;
    CHECK(chronvs_phone_reply_text(widest, sizeof(widest), INT32_MIN, emoji) > 1440);
}

static void test_emoji_restore(void) {
    /* What Gadgetbridge sends for "Pedido ❤️🍔 🐯🦁🦊 😉 🚀" with Text as Bitmaps off. */
    char text[97] = "Pedido <3\xef\xb8\x8f:hamburger: :tiger::lion_face::fox_face: ;-) :rocket: :no_such_name:";
    chronvs_phone_emoji_restore(text, sizeof(text));
    CHECK(!strcmp(text, "Pedido \xe2\x9d\xa4\xef\xb8\x8f\xf0\x9f\x8d\x94 \xf0\x9f\x90\xaf\xf0\x9f\xa6\x81"
                        "\xf0\x9f\xa6\x8a \xf0\x9f\x98\x89 \xf0\x9f\x9a\x80 :no_such_name:"));
    char plain[32] = "12:30:45 x<30 O:-) :+1:";
    chronvs_phone_emoji_restore(plain, sizeof(plain));
    CHECK(!strcmp(plain, "12:30:45 x<30 \xf0\x9f\x98\x87 \xf0\x9f\x91\x8d"));
    /* Growth drops whole characters from the end. */
    char tight[6] = ":):)";
    chronvs_phone_emoji_restore(tight, sizeof(tight));
    CHECK(!strcmp(tight, "\xf0\x9f\x99\x82:"));
    char full[8] = "ab:)c\xc3\xa9";
    chronvs_phone_emoji_restore(full, sizeof(full));
    CHECK(!strcmp(full, "ab\xf0\x9f\x99\x82" "c"));
    /* The longest name and the emoticons of the larger set. */
    char names[128] = ":smiling_face_with_smiling_eyes_and_hand_covering_mouth: :-( (-: :-/ ";
    chronvs_phone_emoji_restore(names, sizeof(names));
    CHECK(!strcmp(names, "\xf0\x9f\xa4\xad \xe2\x98\xb9 \xf0\x9f\x99\x83 \xf0\x9f\x98\x95 "));
    char untouched[16] = "Sem emoji";
    chronvs_phone_emoji_restore(untouched, sizeof(untouched));
    CHECK(!strcmp(untouched, "Sem emoji"));
}

static void test_sms(void) {
    char line[200];
    CHECK(chronvs_phone_sms_text(line, sizeof(line), "+55 (11) 9-1234", "Oi \"a\" \xf0\x9f\x98\x8a") == strlen(line));
    CHECK(!strcmp(line, "{\"t\":\"notify\",\"n\":\"REPLY\",\"tel\":\"+551191234\",\"msg\":\"Oi \\\"a\\\" \\ud83d\\ude0a\"}\r\n"));
    CHECK(chronvs_phone_sms_text(line, sizeof(line), "1+2", "x") > 0 && strstr(line, "\"tel\":\"12\""));
    CHECK(chronvs_phone_sms_text(line, sizeof(line), "+", "x") == 0);
    CHECK(chronvs_phone_sms_text(line, 40, "123", "mensagem longa demais") == 0);
}

static void test_calendar_sync(void) {
    chronvs_phone_feature_t packet;
    CHECK(chronvs_phone_feature_parse("GB({\"t\":\"force_calendar_sync_start\"})", &packet) &&
          packet.kind == CHRONVS_PHONE_FEATURE_CALENDAR_SYNC);
    char line[160];
    const int32_t ids[] = {12, -3, 2147483647};
    CHECK(chronvs_phone_calendar_sync_text(line, sizeof(line), ids, 3) == strlen(line));
    CHECK(!strcmp(line, "{\"t\":\"force_calendar_sync\",\"ids\":[12,-3,2147483647]}\r\n"));
    CHECK(chronvs_phone_calendar_sync_text(line, sizeof(line), ids, 0) > 0);
    CHECK(!strcmp(line, "{\"t\":\"force_calendar_sync\",\"ids\":[]}\r\n"));
    char small[30];
    CHECK(chronvs_phone_calendar_sync_text(small, sizeof(small), ids, 3) == 0);
}

static void test_existing_features(void) {
    chronvs_phone_feature_t f;
    CHECK(feature("GB({\"t\":\"alarm\",\"d\":[{\"h\":7,\"m\":30,\"rep\":1,\"on\":true}]})", &f));
    CHECK(f.kind == CHRONVS_PHONE_FEATURE_ALARMS && f.data.alarms[0].hour == 7 &&
          f.data.alarms[0].days == 2 && f.data.alarms[0].enabled);
    CHECK(feature("GB({\"t\":\"weather\",\"temp\":300.15,\"hi\":303.15,\"lo\":293.15,\"hum\":60,"
                  "\"code\":800,\"loc\":\"S\\u00e3o Paulo\"})", &f));
    CHECK(f.kind == CHRONVS_PHONE_FEATURE_WEATHER && f.data.weather.weather_code == 0);
    CHECK(feature("GB({\"t\":\"musicinfo\",\"track\":\"Faixa\",\"artist\":\"Artista\"})", &f));
    CHECK(f.kind == CHRONVS_PHONE_FEATURE_TRACK && !strcmp(f.data.music.track, "Faixa"));
    CHECK(feature("GB({\"t\":\"musicstate\",\"state\":\"play\"})", &f) && f.data.active);
    CHECK(feature("GB({\"t\":\"find\",\"n\":true})", &f) && f.kind == CHRONVS_PHONE_FEATURE_FIND);
}

static void test_calendar(void) {
    chronvs_phone_feature_t f;
    CHECK(feature("GB({\"t\":\"calendar\",\"id\":1234,\"type\":0,\"timestamp\":1766152800,"
                  "\"durationInSeconds\":3600,\"title\":\"Reuni\\u00e3o\",\"description\":\"Pauta longa\","
                  "\"location\":\"Sala 2\",\"calName\":\"Trabalho\",\"color\":-16776961,\"allDay\":false})", &f));
    CHECK(f.kind == CHRONVS_PHONE_FEATURE_CALENDAR);
    CHECK(f.data.event.id == 1234 && f.data.event.start == 1766152800u && f.data.event.duration == 3600);
    CHECK(!f.data.event.all_day && !f.data.event.alerted);
    CHECK(!strcmp(f.data.event.title, "Reuni\xc3\xa3o") && !strcmp(f.data.event.location, "Sala 2"));

    CHECK(feature("GB({\"t\":\"calendar\",\"id\":7,\"timestamp\":1766102400,\"allDay\":true})", &f));
    CHECK(f.data.event.all_day && f.data.event.duration == 0 && !strcmp(f.data.event.title, "Evento"));
    CHECK(!f.data.event.location[0]);

    /* Long titles are truncated on a UTF-8 boundary. */
    CHECK(feature("GB({\"t\":\"calendar\",\"id\":8,\"timestamp\":1766102400,\"title\":\""
                  "\\u00e1\\u00e1\\u00e1\\u00e1\\u00e1\\u00e1\\u00e1\\u00e1\\u00e1\\u00e1\\u00e1\\u00e1"
                  "\\u00e1\\u00e1\\u00e1\\u00e1\\u00e1\\u00e1\\u00e1\\u00e1\\u00e1\\u00e1\\u00e1\\u00e1"
                  "\\u00e1\\u00e1\\u00e1\\u00e1\\u00e1\\u00e1\\u00e1\\u00e1\\u00e1\\u00e1\\u00e1\\u00e1\"})", &f));
    CHECK(strlen(f.data.event.title) == 62);

    CHECK(!feature("GB({\"t\":\"calendar\",\"timestamp\":1766102400})", &f));
    CHECK(!feature("GB({\"t\":\"calendar\",\"id\":1,\"timestamp\":12})", &f));
    CHECK(!feature("GB({\"t\":\"calendar\",\"id\":1,\"timestamp\":1766102400,\"durationInSeconds\":-5})", &f));
    CHECK(!feature("GB({\"t\":\"calendar\",\"id\":1,\"timestamp\":1766102400,\"allDay\":\"x\"})", &f));

    CHECK(feature("GB({\"t\":\"calendar-\",\"id\":1234})", &f));
    CHECK(f.kind == CHRONVS_PHONE_FEATURE_CALENDAR_REMOVE && f.data.id == 1234);
    CHECK(!feature("GB({\"t\":\"calendar-\"})", &f));
}

static void test_calls(void) {
    chronvs_phone_feature_t f;
    CHECK(feature("GB({\"t\":\"call\",\"cmd\":\"incoming\",\"name\":\"Jo\\u00e3o\",\"number\":\"+5511999990000\"})", &f));
    CHECK(f.kind == CHRONVS_PHONE_FEATURE_CALL && f.data.call.state == CHRONVS_CALL_INCOMING);
    CHECK(!strcmp(f.data.call.name, "Jo\xc3\xa3o") && !strcmp(f.data.call.number, "+5511999990000"));
    static const struct { const char *command; uint8_t state; } cases[] = {
        {"outgoing", CHRONVS_CALL_OUTGOING}, {"start", CHRONVS_CALL_ACTIVE},
        {"accept", CHRONVS_CALL_ACTIVE}, {"end", CHRONVS_CALL_ENDED},
        {"reject", CHRONVS_CALL_ENDED}, {"ignore", CHRONVS_CALL_ENDED},
    };
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        char line[128];
        snprintf(line, sizeof(line), "GB({\"t\":\"call\",\"cmd\":\"%s\",\"name\":\"\",\"number\":\"\"})",
                 cases[i].command);
        CHECK(feature(line, &f) && f.data.call.state == cases[i].state && !f.data.call.name[0]);
    }
    CHECK(!feature("GB({\"t\":\"call\",\"cmd\":\"hold\"})", &f));
    CHECK(!feature("GB({\"t\":\"call\",\"name\":\"X\"})", &f));
}

static void test_outgoing(void) {
    unsigned count = 0;
    for (unsigned i = 0; i < CHRONVS_PHONE_COMMAND_COUNT; ++i) {
        const char *text = chronvs_phone_command_text(i);
        CHECK(text != NULL);
        if (!text) continue;
        const size_t length = strlen(text);
        /* Gadgetbridge drops the byte before LF; what remains must be JSON. */
        CHECK(length > 4 && text[length - 2] == '\r' && text[length - 1] == '\n');
        CHECK(text[0] == '{' && text[length - 3] == '}');
        CHECK(!strchr(text, '\n') || strchr(text, '\n') == text + length - 1);
        ++count;
    }
    CHECK(count == 16);
    CHECK(!strcmp(chronvs_phone_command_text(CHRONVS_PHONE_CALL_REJECT), "{\"t\":\"call\",\"n\":\"REJECT\"}\r\n"));
    CHECK(!strcmp(chronvs_phone_command_text(CHRONVS_PHONE_CALL_ACCEPT), "{\"t\":\"call\",\"n\":\"ACCEPT\"}\r\n"));
    CHECK(chronvs_phone_command_text(CHRONVS_PHONE_COMMAND_COUNT) == NULL);
}

static void test_photos(void) {
    chronvs_phone_photo_line_t line;
    CHECK(chronvs_phone_photo_parse("GB({\"t\":\"chronvs-img\",\"id\":42,\"w\":160,\"h\":120,\"n\":9000})",
                                    &line) == CHRONVS_PHOTO_LINE_START);
    CHECK(line.id == 42 && line.width == 160 && line.height == 120 && line.size == 9000);
    /* Out of the slot: too wide, too big, missing size. */
    CHECK(chronvs_phone_photo_parse("GB({\"t\":\"chronvs-img\",\"id\":1,\"w\":241,\"h\":10,\"n\":10})",
                                    &line) == CHRONVS_PHOTO_LINE_NONE);
    CHECK(chronvs_phone_photo_parse("GB({\"t\":\"chronvs-img\",\"id\":1,\"w\":10,\"h\":10,\"n\":24577})",
                                    &line) == CHRONVS_PHOTO_LINE_NONE);
    CHECK(chronvs_phone_photo_parse("GB({\"t\":\"chronvs-img\",\"id\":1,\"w\":10,\"h\":10})",
                                    &line) == CHRONVS_PHOTO_LINE_NONE);
    CHECK(chronvs_phone_photo_parse("GB({\"t\":\"notify\",\"id\":1})", &line) == CHRONVS_PHOTO_LINE_NONE);
    CHECK(!line.background);
    /* The watch-face photo: same lines, "chronvs-bg", a positive id. */
    CHECK(chronvs_phone_photo_parse("GB({\"t\":\"chronvs-bg\",\"id\":77,\"w\":240,\"h\":240,\"n\":20000})",
                                    &line) == CHRONVS_PHOTO_LINE_START);
    CHECK(line.background && line.id == 77 && line.width == 240);
    CHECK(chronvs_phone_photo_parse("GB({\"t\":\"chronvs-bg\",\"id\":0,\"w\":240,\"h\":240,\"n\":20000})",
                                    &line) == CHRONVS_PHOTO_LINE_NONE);

    /* Chunk with an escaped '/' as some JSON writers send it. */
    const char *chunk = "GB({\"t\":\"chronvs-img\",\"id\":42,\"o\":1536,\"d\":\"/9j\\/4AA=\"})";
    CHECK(chronvs_phone_photo_parse(chunk, &line) == CHRONVS_PHOTO_LINE_CHUNK);
    CHECK(line.id == 42 && line.offset == 1536);
    chronvs_base64_t state = {0};
    uint8_t out[8];
    const char *cursor = line.data;
    CHECK(chronvs_base64_decode(&state, &cursor, line.data_end, out, sizeof(out)) == 5);
    CHECK(cursor == line.data_end);
    static const uint8_t expected[] = {0xff, 0xd8, 0xff, 0xe0, 0x00};
    CHECK(!memcmp(out, expected, sizeof(expected)));

    /* Small output buffer: decoding resumes where it stopped. */
    const char *text = "SGVsbG8sIENocm9udnMh"; /* "Hello, Chronvs!" */
    const char *end = text + strlen(text);
    char decoded[32] = "";
    size_t total = 0;
    state = (chronvs_base64_t){0};
    cursor = text;
    for (int bytes; (bytes = chronvs_base64_decode(&state, &cursor, end, (uint8_t *)decoded + total, 4)) > 0;)
        total += (size_t)bytes;
    CHECK(total == 15 && !memcmp(decoded, "Hello, Chronvs!", 15));
    const char *bad = "AB*D";
    cursor = bad;
    state = (chronvs_base64_t){0};
    CHECK(chronvs_base64_decode(&state, &cursor, bad + 4, out, sizeof(out)) == -1);
}

static void test_log(void) {
    chronvs_phone_hello_t hello;
    CHECK(chronvs_phone_hello_parse("GB({\"t\":\"chronvs\",\"v\":1,\"log\":1})", &hello));
    CHECK(hello.version == 1 && hello.log);
    CHECK(chronvs_phone_hello_parse("GB({\"t\":\"chronvs\",\"log\":false})", &hello));
    CHECK(hello.version == 0 && !hello.log);
    CHECK(!chronvs_phone_hello_parse("GB({\"t\":\"chronvs-img\",\"id\":1})", &hello));
    CHECK(!chronvs_phone_hello_parse("GB({\"t\":\"chronvs\"", &hello));

    char out[200];
    size_t used;
    const char *text = "I (10) a: \"x\"\\y\nW (20) b: two\n";
    size_t length = chronvs_phone_log_format(out, sizeof(out), 7, 0, text, strlen(text), &used);
    CHECK(used == strlen(text) && length == strlen(out));
    CHECK(!strcmp(out, "{\"t\":\"chronvs-log\",\"p\":7,\"msg\":"
                       "\"I (10) a: \\\"x\\\"\\\\y\\nW (20) b: two\\n\"}\r\n"));
    length = chronvs_phone_log_format(out, sizeof(out), 9, 30, "E (1) c: z\n", 11, &used);
    CHECK(used == 11 && strstr(out, "\"lost\":30,") && !strcmp(out + length - 2, "\r\n"));
    /* Only whole lines when the second one does not fit. */
    char small[60];
    length = chronvs_phone_log_format(small, sizeof(small), 0, 0, "I (1) a: ok\nI (2) b: long line\n", 33, &used);
    CHECK(used == 12 && strstr(small, "ok\\n\"}") && length == strlen(small));
    /* A single line longer than the space is cut. */
    char tiny[48];
    length = chronvs_phone_log_format(tiny, sizeof(tiny), 0, 0, "I (1) aaaaaaaaaaaaaaaa\n", 23, &used);
    CHECK(used > 0 && used < 23 && length == strlen(tiny) && !strcmp(tiny + length - 4, "\"}\r\n"));
    CHECK(strstr(tiny, "\"msg\":\"I (1) a"));
    CHECK(!chronvs_phone_log_format(tiny, 10, 0, 0, "I\n", 2, &used) && used == 0);
    /* A trailing piece without a line break waits for the next call. */
    length = chronvs_phone_log_format(out, sizeof(out), 0, 0, "I (1) a: ok\nI (2) b: par", 24, &used);
    CHECK(used == 12 && strstr(out, "ok\\n\"}"));
    length = chronvs_phone_log_format(out, sizeof(out), 0, 0, "I (2) b: par", 12, &used);
    CHECK(used == 12 && length == strlen(out));
}

static void test_phone_status(void) {
    chronvs_phone_feature_t packet;
    CHECK(chronvs_phone_feature_parse(
        "GB({\"t\":\"chronvs-phone\",\"bat\":82,\"chg\":1,\"ring\":2,\"alarm\":14189190})", &packet));
    CHECK(packet.kind == CHRONVS_PHONE_FEATURE_STATUS);
    CHECK(packet.data.status.battery == 82 && packet.data.status.charging);
    CHECK(packet.data.status.ringer == CHRONVS_RINGER_SILENT && packet.data.status.alarm_minute == 14189190);
    CHECK(chronvs_phone_feature_parse("GB({\"t\":\"chronvs-phone\",\"bat\":-1,\"chg\":0,\"ring\":0,\"alarm\":0})",
                                      &packet));
    CHECK(packet.data.status.battery == -1 && !packet.data.status.charging && !packet.data.status.alarm_minute);
    CHECK(!chronvs_phone_feature_parse("GB({\"t\":\"chronvs-phone\",\"bat\":101})", &packet));
    CHECK(!chronvs_phone_feature_parse("GB({\"t\":\"chronvs-phone\",\"ring\":3})", &packet));
    CHECK(!strcmp(chronvs_phone_command_text(CHRONVS_PHONE_RINGER_SILENT),
                  "{\"t\":\"chronvs-cmd\",\"n\":\"ring-silent\"}\r\n"));
}

static void test_camera_and_nav(void) {
    chronvs_phone_feature_t packet;
    CHECK(chronvs_phone_feature_parse("GB({\"t\":\"chronvs-cam\",\"s\":\"shot\"})", &packet));
    CHECK(packet.kind == CHRONVS_PHONE_FEATURE_CAMERA && packet.data.id == CHRONVS_CAMERA_SHOT);
    CHECK(!chronvs_phone_feature_parse("GB({\"t\":\"chronvs-cam\",\"s\":\"zoom\"})", &packet));
    CHECK(chronvs_phone_feature_parse(
        "GB({\"t\":\"chronvs-nav\",\"instr\":\"Vire \\u00e0 direita\",\"dist\":\"300 m\",\"act\":5,"
        "\"eta\":\"14:32\"})", &packet));
    CHECK(packet.kind == CHRONVS_PHONE_FEATURE_NAV && packet.data.nav.action == 5);
    CHECK(!strcmp(packet.data.nav.distance, "300 m") && !strcmp(packet.data.nav.eta, "14:32"));
    CHECK(!strncmp(packet.data.nav.instruction, "Vire ", 5));
    CHECK(!chronvs_phone_feature_parse("GB({\"t\":\"chronvs-nav\",\"act\":19})", &packet));
}

static void test_sync(void) {
    chronvs_phone_contact_t contacts[CHRONVS_PHONE_CONTACT_LIMIT];
    unsigned count = 0;
    const char *list = "GB({\"t\":\"chronvs-contacts\",\"c\":[{\"n\":\"Casa\",\"p\":\"+55 (11) 9000-0001\"},"
                       "{\"n\":\"Caf\\u00e9\",\"p\":\"0800\"}]})";
    CHECK(chronvs_phone_sync_kind(list) == CHRONVS_SYNC_LINE_CONTACTS);
    CHECK(chronvs_phone_sync_parse_contacts(list, contacts, &count) && count == 2);
    CHECK(!strcmp(contacts[0].phone, "+551190000001") && !strcmp(contacts[1].name, "Caf\xc3\xa9"));
    CHECK(chronvs_phone_sync_parse_contacts("GB({\"t\":\"chronvs-contacts\",\"c\":[]})", contacts, &count) &&
          count == 0);
    CHECK(!chronvs_phone_sync_parse_contacts("GB({\"t\":\"chronvs-contacts\",\"c\":[{\"n\":\"X\"}]})", contacts,
                                             &count));

    {
        const char *line = "GB({\"t\":\"chronvs-face\",\"name\":\"Digital\",\"bg\":\"0B1510\","
                           "\"els\":\"time,206,190,4,F2F2E9;date,206,270,2,D2D8CE\"})";
        char name[24], spec[256];
        uint32_t background = 1;
        CHECK(chronvs_phone_sync_kind(line) == CHRONVS_SYNC_LINE_FACE);
        CHECK(chronvs_phone_sync_parse_face(line, name, sizeof(name), &background, spec, sizeof(spec)) &&
              !strcmp(name, "Digital") && background == 0x0B1510 &&
              !strcmp(spec, "time,206,190,4,F2F2E9;date,206,270,2,D2D8CE"));
        /* Back to the classic dial: empty elements, no name or colour. */
        CHECK(chronvs_phone_sync_parse_face("GB({\"t\":\"chronvs-face\",\"els\":\"\"})", name, sizeof(name),
                                            &background, spec, sizeof(spec)) && !spec[0] && background == 0);
        CHECK(!chronvs_phone_sync_parse_face("GB({\"t\":\"chronvs-face\",\"bg\":\"0B15\",\"els\":\"\"})", name,
                                             sizeof(name), &background, spec, sizeof(spec)));
        CHECK(!chronvs_phone_sync_parse_face("GB({\"t\":\"chronvs-face\",\"name\":\"x\"})", name, sizeof(name),
                                             &background, spec, sizeof(spec)));
    }

    chronvs_sync_config_t config;
    CHECK(chronvs_phone_sync_kind("GB({\"t\":\"chronvs-cfg\",\"light\":0})") == CHRONVS_SYNC_LINE_CONFIG);
    CHECK(chronvs_phone_sync_parse_config("GB({\"t\":\"chronvs-cfg\",\"light\":0})", &config) &&
          config.light == 0 && config.power == -1);
    CHECK(chronvs_phone_sync_parse_config("GB({\"t\":\"chronvs-cfg\",\"light\":75,\"power\":2})", &config) &&
          config.light == 75 && config.power == 2);
    CHECK(!chronvs_phone_sync_parse_config("GB({\"t\":\"chronvs-cfg\",\"light\":60})", &config));
    CHECK(chronvs_phone_sync_parse_config("GB({\"t\":\"chronvs-cfg\",\"power\":3})", &config) && config.power == 3);
    CHECK(!chronvs_phone_sync_parse_config("GB({\"t\":\"chronvs-cfg\",\"power\":4})", &config));
    CHECK(chronvs_phone_sync_parse_config("GB({\"t\":\"chronvs-cfg\",\"light\":0})", &config) &&
          config.sleep == -1 && config.sleep_from == -1 && config.sleep_to == -1);
    CHECK(chronvs_phone_sync_parse_config("GB({\"t\":\"chronvs-cfg\",\"sleep\":1,\"sleep_from\":1380,\"sleep_to\":420})", &config) &&
          config.light == -1 && config.sleep == 1 && config.sleep_from == 1380 && config.sleep_to == 420);
    CHECK(!chronvs_phone_sync_parse_config("GB({\"t\":\"chronvs-cfg\",\"sleep_to\":1440})", &config));
    CHECK(!chronvs_phone_sync_parse_config("GB({\"t\":\"chronvs-cfg\",\"sleep\":2})", &config));
    CHECK(config.link == -1);
    CHECK(chronvs_phone_sync_parse_config("GB({\"t\":\"chronvs-cfg\",\"light\":35,\"power\":3,\"sleep\":1,"
          "\"sleep_from\":1260,\"sleep_to\":360,\"link\":2})", &config) && config.link == 2 && config.sleep_to == 360);
    CHECK(!chronvs_phone_sync_parse_config("GB({\"t\":\"chronvs-cfg\",\"link\":3})", &config));

    unsigned slot;
    char text[Notas_TEXT_BYTES];
    const char *put = "GB({\"t\":\"chronvs-note\",\"slot\":3,\"text\":\"Lista\\nleite \\u00e0s 8\"})";
    CHECK(chronvs_phone_sync_kind(put) == CHRONVS_SYNC_LINE_NOTE_PUT);
    CHECK(chronvs_phone_sync_parse_note(put, &slot, text, sizeof(text)) && slot == 3);
    CHECK(!strcmp(text, "Lista\nleite \xc3\xa0s 8"));
    CHECK(chronvs_phone_sync_kind("GB({\"t\":\"chronvs-note-get\",\"slot\":11})") == CHRONVS_SYNC_LINE_NOTE_GET);
    CHECK(chronvs_phone_sync_parse_note("GB({\"t\":\"chronvs-note-get\",\"slot\":11})", &slot, NULL, 0) &&
          slot == 11);
    CHECK(!chronvs_phone_sync_parse_note("GB({\"t\":\"chronvs-note-get\",\"slot\":12})", &slot, NULL, 0));
    CHECK(chronvs_phone_sync_kind("GB({\"t\":\"notify\",\"id\":1})") == CHRONVS_SYNC_LINE_NONE);

    char line[CHRONVS_PHONE_NOTE_LINE_BYTES];
    {
        char list[CHRONVS_PHONE_REMINDERS_LINE_BYTES];
        const chronvs_phone_reminder_t items[] = {{26, 12, 24, 9, 30, 0, "Ligar \"já\""}, {26, 12, 25, 18, 5, 1, "Ceia"}};
        CHECK(chronvs_phone_reminders_text(list, sizeof(list), items, 2) > 0);
        CHECK(!strcmp(list, "{\"t\":\"chronvs-reminders\",\"r\":[{\"at\":\"2026-12-24T09:30\",\"done\":0,"
                            "\"s\":\"Ligar \\\"j\\u00e1\\\"\"},{\"at\":\"2026-12-25T18:05\",\"done\":1,\"s\":\"Ceia\"}]}\r\n"));
        CHECK(chronvs_phone_reminders_text(list, sizeof(list), items, 0) > 0 &&
              !strcmp(list, "{\"t\":\"chronvs-reminders\",\"r\":[]}\r\n"));
        /* Twelve titles of 40 emoji still fit: each is cut at whole characters. */
        char emoji[161] = "";
        for (int i = 0; i < 40; ++i) strcat(emoji, "\xf0\x9f\x98\x80");
        chronvs_phone_reminder_t full[12];
        for (int i = 0; i < 12; ++i) full[i] = (chronvs_phone_reminder_t){26, 12, 24, 9, 30, 0, emoji};
        const size_t n = chronvs_phone_reminders_text(list, sizeof(list), full, 12);
        CHECK(n > 0 && n < sizeof(list) && strstr(list, "\\ud83d\\ude00\"}]}"));
        const chronvs_phone_watch_alarm_t alarms[] = {{7, 0, 62}, {23, 59, 127}};
        CHECK(chronvs_phone_alarms_text(list, sizeof(list), alarms, 2) > 0 &&
              !strcmp(list, "{\"t\":\"chronvs-alarms\",\"a\":[{\"h\":7,\"m\":0,\"d\":62},{\"h\":23,\"m\":59,\"d\":127}]}\r\n"));
        chronvs_phone_watch_alarm_t twelve[12];
        for (int i = 0; i < 12; ++i) twelve[i] = (chronvs_phone_watch_alarm_t){23, 59, 127};
        CHECK(chronvs_phone_alarms_text(list, CHRONVS_PHONE_ALARMS_LINE_BYTES, twelve, 12) > 0);
    }
    CHECK(chronvs_phone_note_text(line, sizeof(line), 3, 42, "Lista\nleite \xc3\xa0s 8") > 0);
    CHECK(!strcmp(line, "{\"t\":\"chronvs-note\",\"slot\":3,\"rev\":42,\"text\":\"Lista\\nleite \\u00e0s 8\"}\r\n"));
    const uint32_t revisions[Notas_NOTE_LIMIT] = {5, 0, 0, 42};
    CHECK(chronvs_phone_sync_notes_text(line, sizeof(line), revisions) > 0);
    CHECK(!strcmp(line, "{\"t\":\"chronvs-notes\",\"rev\":[5,0,0,42,0,0,0,0,0,0,0,0]}\r\n"));

    CHECK(chronvs_phone_sync_kind("GB({\"t\":\"chronvs-shot\"})") == CHRONVS_SYNC_LINE_SHOT);
    const uint8_t pixels[] = {0x12, 0x34, 0x12, 0x34, 0x12, 0x34, 0xff, 0x00};
    uint8_t row[16];
    CHECK(chronvs_phone_shot_row(row, sizeof(row), 5, 7, pixels, 4) == 9);
    const uint8_t expected[] = {7, 5, 2, 3, 0x12, 0x34, 1, 0xff, 0x00};
    CHECK(!memcmp(row, expected, sizeof(expected)));
    CHECK(chronvs_phone_shot_row(row, 5, 5, 7, pixels, 4) == 0);
    CHECK(chronvs_phone_shot_line(line, sizeof(line), 2, (const uint8_t *)"Man", 3) > 0);
    CHECK(!strcmp(line, "{\"t\":\"chronvs-shot\",\"i\":2,\"d\":\"TWFu\"}\r\n"));
    CHECK(chronvs_phone_shot_line(line, sizeof(line), 3, (const uint8_t *)"Ma", 2) > 0);
    CHECK(!strcmp(line, "{\"t\":\"chronvs-shot\",\"i\":3,\"d\":\"TWE=\"}\r\n"));
}

static void test_ota(void) {
    chronvs_ota_line_t line;
    CHECK(chronvs_phone_ota_parse("GB({\"t\":\"chronvs-ota\",\"n\":1270536})", &line) == CHRONVS_OTA_LINE_START);
    CHECK(line.size == 1270536);
    CHECK(chronvs_phone_ota_parse("GB({\"t\":\"chronvs-ota\",\"o\":1536,\"d\":\"QUJD\"})", &line) ==
          CHRONVS_OTA_LINE_CHUNK);
    CHECK(line.offset == 1536 && line.data_end - line.data == 4 && !strncmp(line.data, "QUJD", 4));
    CHECK(chronvs_phone_ota_parse("GB({\"t\":\"chronvs-ota\",\"end\":1})", &line) == CHRONVS_OTA_LINE_END);
    CHECK(chronvs_phone_ota_parse("GB({\"t\":\"chronvs-ota\",\"abort\":1})", &line) == CHRONVS_OTA_LINE_ABORT);
    CHECK(chronvs_phone_ota_parse("GB({\"t\":\"chronvs-ota\",\"state\":\"latest\"})", &line) ==
          CHRONVS_OTA_LINE_STATE);
    CHECK(line.answer == CHRONVS_OTA_ANSWER_LATEST);
    CHECK(chronvs_phone_ota_parse("GB({\"t\":\"chronvs-ota\",\"state\":\"sending\"})", &line) ==
          CHRONVS_OTA_LINE_STATE);
    CHECK(line.answer == CHRONVS_OTA_ANSWER_SENDING);
    CHECK(chronvs_phone_ota_parse("GB({\"t\":\"chronvs-ota\",\"state\":\"later\"})", &line) ==
          CHRONVS_OTA_LINE_NONE);
    CHECK(chronvs_phone_ota_parse("GB({\"t\":\"chronvs-ota\",\"n\":0})", &line) == CHRONVS_OTA_LINE_NONE);
    CHECK(chronvs_phone_ota_parse("GB({\"t\":\"chronvs-ota\",\"o\":-1,\"d\":\"QQ==\"})", &line) ==
          CHRONVS_OTA_LINE_NONE);
    CHECK(chronvs_phone_ota_parse("GB({\"t\":\"chronvs-img\",\"n\":5})", &line) == CHRONVS_OTA_LINE_NONE);
    CHECK(chronvs_phone_ota_parse("GB({\"t\":\"chronvs-ota\",\"n\":5", &line) == CHRONVS_OTA_LINE_NONE);
    char out[64];
    CHECK(chronvs_phone_ota_ack_text(out, sizeof(out), 3072) &&
          !strcmp(out, "{\"t\":\"chronvs-ota\",\"ack\":3072}\r\n"));
    CHECK(chronvs_phone_ota_error_text(out, sizeof(out), "image too large") &&
          !strcmp(out, "{\"t\":\"chronvs-ota\",\"err\":\"image too large\"}\r\n"));
    CHECK(!chronvs_phone_ota_ack_text(out, 10, 3072));
}

int main(void) {
    test_ota();
    test_phone_status();
    test_camera_and_nav();
    test_sync();
    test_log();
    test_photos();
    test_calendar_sync();
    test_sms();
    test_emoji_restore();
    test_framing_and_time();
    test_notifications();
    test_existing_features();
    test_calendar();
    test_calls();
    test_outgoing();
    test_reply();
    if (failures) {
        printf("%d phone protocol check(s) failed\n", failures);
        return 1;
    }
    puts("Phone protocol tests passed");
    return 0;
}
