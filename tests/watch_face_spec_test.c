/* Watch face element strings (docs/watch-faces.md). */
#include "services/watch_face_spec.h"

#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

int main(void) {
    chronvs_face_t face;
    uint32_t color;
    CHECK(chronvs_face_parse_color("F2B84B", &color) && color == 0xF2B84B);
    CHECK(!chronvs_face_parse_color("F2B84", &color));
    CHECK(!chronvs_face_parse_color("F2B84BB", &color));
    CHECK(!chronvs_face_parse_color("#F2B84", &color));

    /* A digital face. */
    CHECK(chronvs_face_parse("time,206,190,4,F2F2E9;date,206,270,2,D2D8CE;temp,300,110,2,F2B84B;"
                             "text,206,330,1,748173,Tempus", 0x0B1510, &face) == 4);
    CHECK(face.background == 0x0B1510);
    CHECK(face.elements[0].kind == CHRONVS_FACE_TIME && face.elements[0].size == 4);
    CHECK(face.elements[0].x == 206 && face.elements[0].y == 190 && face.elements[0].color == 0xF2F2E9);
    CHECK(face.elements[3].kind == CHRONVS_FACE_LABEL && !strcmp(face.elements[3].text, "Tempus"));

    /* An analog one, with defaults and an optional seconds hand. */
    CHECK(chronvs_face_parse("ring,206,206,200,637461;ticks,206,206,190,F2F2E9;"
                             "hands,206,206,150,F2F2E9,E47470;disk,206,206,6,F2B84B", 0, &face) == 4);
    CHECK(face.elements[0].extra == 2);
    CHECK(face.elements[1].extra == 12);
    CHECK(face.elements[2].extra == 0xE47470);
    CHECK(face.elements[3].extra == -1);
    CHECK(chronvs_face_parse("hands,206,206,150,F2F2E9", 0, &face) == 1 && face.elements[0].extra == -1);
    CHECK(chronvs_face_parse("ring,206,206,200,637461,6", 0, &face) == 1 && face.elements[0].extra == 6);
    /* Separate hands: default and given widths, anywhere on the face. */
    CHECK(chronvs_face_parse("hhand,206,206,90,F2F2E9;mhand,206,206,150,F2F2E9,4;shand,120,206,40,E47470", 0,
                             &face) == 3);
    CHECK(face.elements[0].kind == CHRONVS_FACE_HOUR_HAND && face.elements[0].extra == 10);
    CHECK(face.elements[1].kind == CHRONVS_FACE_MINUTE_HAND && face.elements[1].extra == 4);
    CHECK(face.elements[2].kind == CHRONVS_FACE_SECOND_HAND && face.elements[2].extra == 2 && face.elements[2].x == 120);
    CHECK(chronvs_face_parse("shand,206,206,150,E47470,25", 0, &face) == 0);

    /* Unknown kinds and bad items are skipped; the rest stays. */
    CHECK(chronvs_face_parse("steps,10,10,2,FFFFFF;time,206,206,4,FFFFFF", 0, &face) == 1);
    CHECK(chronvs_face_parse("time,413,206,4,FFFFFF", 0, &face) == 0);      /* x out of range */
    CHECK(chronvs_face_parse("time,206,206,5,FFFFFF", 0, &face) == 1);      /* 80 px digits */
    CHECK(chronvs_face_parse("time,206,206,6,FFFFFF", 0, &face) == 0);      /* text size 1-5 */
    CHECK(chronvs_face_parse("time,206,206,4,FFFFF", 0, &face) == 0);       /* colour */
    CHECK(chronvs_face_parse("time,206,206", 0, &face) == 0);               /* fields */
    CHECK(chronvs_face_parse("text,206,206,2,FFFFFF", 0, &face) == 0);      /* text needs text */
    CHECK(chronvs_face_parse("text,206,206,2,FFFFFF,a,b", 0, &face) == 0);  /* no commas in text */
    CHECK(chronvs_face_parse("text,206,206,2,FFFFFF,123456789012345678901234", 0, &face) == 0);
    CHECK(chronvs_face_parse("ring,206,206,207,FFFFFF", 0, &face) == 0);    /* radius */
    CHECK(chronvs_face_parse("time,2x6,206,4,FFFFFF", 0, &face) == 0);
    CHECK(chronvs_face_parse(";;time,206,206,4,FFFFFF;", 0, &face) == 1);
    CHECK(chronvs_face_parse("", 0, &face) == 0);

    /* At most CHRONVS_FACE_MAX elements. */
    char many[1024] = "";
    for (int i = 0; i < 20; ++i) strcat(many, "disk,206,206,5,FFFFFF;");
    CHECK(chronvs_face_parse(many, 0, &face) == CHRONVS_FACE_MAX);

    CHECK(chronvs_face_kind_is_text(CHRONVS_FACE_TIME) && !chronvs_face_kind_is_text(CHRONVS_FACE_WICON));
    CHECK(!chronvs_face_kind_is_text(CHRONVS_FACE_RING) && !chronvs_face_kind_is_text(CHRONVS_FACE_SECOND_HAND));
    CHECK(chronvs_face_kind_is_numeric(CHRONVS_FACE_TEMP) && !chronvs_face_kind_is_numeric(CHRONVS_FACE_DATE));
    /* The photo needs its id; the colour fills the screen while it is missing. */
    CHECK(chronvs_face_parse("photo,206,206,206,0B1510,123456;time,206,206,4,FFFFFF", 0, &face) == 2);
    CHECK(face.elements[0].kind == CHRONVS_FACE_PHOTO && face.elements[0].extra == 123456 &&
          face.elements[0].color == 0x0B1510);
    CHECK(chronvs_face_parse("photo,206,206,206,0B1510", 0, &face) == 0);
    CHECK(chronvs_face_parse("photo,206,206,206,0B1510,0", 0, &face) == 0);
    CHECK(!chronvs_face_kind_is_text(CHRONVS_FACE_PHOTO));
    /* Complications from the phone (v0.5.14). */
    CHECK(chronvs_face_parse("pbat,206,346,1,B7C0B5;pbatarc,206,206,196,F2B84B;palarm,206,96,2,FFFFFF;"
                             "event,206,262,4,F2B84B;etitle,206,300,1,FFFFFF", 0, &face) == 5);
    CHECK(face.elements[0].kind == CHRONVS_FACE_PHONE_BATTERY && chronvs_face_kind_is_text(CHRONVS_FACE_PHONE_BATTERY));
    CHECK(!chronvs_face_kind_is_numeric(CHRONVS_FACE_PHONE_BATTERY)); /* The big digits have no "%". */
    CHECK(face.elements[1].kind == CHRONVS_FACE_PHONE_GAUGE && face.elements[1].extra == 6 &&
          !chronvs_face_kind_is_text(CHRONVS_FACE_PHONE_GAUGE));
    CHECK(face.elements[2].kind == CHRONVS_FACE_PHONE_ALARM && chronvs_face_kind_is_numeric(CHRONVS_FACE_PHONE_ALARM));
    CHECK(face.elements[3].kind == CHRONVS_FACE_EVENT && face.elements[3].size == 4);
    CHECK(face.elements[4].kind == CHRONVS_FACE_EVENT_TITLE && !chronvs_face_kind_is_numeric(CHRONVS_FACE_EVENT_TITLE));
    CHECK(chronvs_face_parse("pbatarc,206,206,196,F2B84B,12", 0, &face) == 1 && face.elements[0].extra == 12);
    CHECK(chronvs_face_parse("pbatarc,206,206,196,F2B84B,0", 0, &face) == 0);
    CHECK(chronvs_face_parse("pbat,206,346,6,B7C0B5", 0, &face) == 0); /* Text sizes are 1 to 5. */
    if (failures) return 1;
    puts("Watch face spec tests passed");
    return 0;
}
