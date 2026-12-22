#include "c3/phone_features.h"
#include "c3/phone_fields.h"

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

typedef chronvs_phone_span_t span_t;

static bool flag(span_t value, bool *set) {
    if (!value.start) return false;
    if (chronvs_phone_span_equal(value, "true") || chronvs_phone_span_equal(value, "1")) *set = true;
    else if (chronvs_phone_span_equal(value, "false") || chronvs_phone_span_equal(value, "0")) *set = false;
    else return false;
    return true;
}

static bool parse_alarm(const char **cursor, chronvs_phone_alarm_t *alarm) {
    const char *p = *cursor;
    if (*p++ != '{') return false;
    int32_t hour = -1, minute = -1, repetition = 0;
    bool enabled = true;
    span_t key, value;
    chronvs_phone_field_result_t field;
    while ((field = chronvs_phone_next_field(&p, &key, &value)) == CHRONVS_FIELD_NEXT) {
        if (chronvs_phone_span_equal(key, "h")) {
            if (!chronvs_phone_read_int(value, &hour)) return false;
        } else if (chronvs_phone_span_equal(key, "m")) {
            if (!chronvs_phone_read_int(value, &minute)) return false;
        } else if (chronvs_phone_span_equal(key, "rep")) {
            if (!chronvs_phone_read_int(value, &repetition)) return false;
        } else if (chronvs_phone_span_equal(key, "on") && !flag(value, &enabled)) return false;
    }
    if (field != CHRONVS_FIELD_END || hour < 0 || hour > 23 || minute < 0 ||
        minute > 59 || repetition < 0 || repetition > 127) return false;
    /* Gadgetbridge bit zero is Monday. The clock service starts on Sunday. */
    *alarm = (chronvs_phone_alarm_t){hour, minute, ((repetition << 1) & 127) | (repetition >> 6), enabled};
    *cursor = chronvs_phone_skip_space(p);
    return true;
}

static bool parse_alarms(span_t value, chronvs_phone_alarm_t *alarms) {
    if (!value.start || *value.start != '[') return false;
    const char *p = chronvs_phone_skip_space(value.start + 1);
    unsigned count = 0;
    while (*p == '{' && count < CHRONVS_PHONE_ALARM_LIMIT) {
        if (!parse_alarm(&p, &alarms[count++])) return false;
        if (*p != ',') break;
        p = chronvs_phone_skip_space(p + 1);
        if (*p != '{') return false;
    }
    return *p == ']' && p + 1 == value.end;
}

static int weather_code(int32_t code) {
    /* Gadgetbridge v1 uses OpenWeather condition codes. Chronvs uses WMO. */
    if (code >= 200 && code <= 232) return 95;
    if (code >= 300 && code <= 321) return 51;
    if (code >= 500 && code <= 531) return code == 511 ? 66 : 63;
    if (code >= 600 && code <= 622) return 73;
    if (code >= 701 && code <= 781) return 45;
    if (code >= 800 && code <= 804) return code == 804 ? 3 : code < 803 ? code - 800 : 2;
    return -1;
}

static bool read_kelvin(span_t field, float *out) {
    if (!field.start) return false;
    char *end;
    float value = strtof(field.start, &end);
    if (end == field.start || end != field.end || !(value >= 183.15f && value <= 343.15f))
        return false;
    *out = value - 273.15f;
    return true;
}

bool chronvs_phone_feature_parse(const char *line, chronvs_phone_feature_t *result) {
    if (strncmp(line, "GB({", 4) != 0) return false;
    enum {
        TYPE, DATA, VERSION, TEMP, HIGH, LOW, HUMIDITY, CODE, LOCATION, TRACK, ARTIST, STATE, FLAG,
        ID, TIMESTAMP, DURATION, TITLE, PLACE, ALL_DAY, COMMAND, NAME, NUMBER, BATTERY, CHARGING,
        RINGER, ALARM, SHOT, INSTRUCTION, DISTANCE, ACTION, ETA,
    };
    static const char *const names[] = {
        "t", "d", "v", "temp", "hi", "lo", "hum", "code", "loc", "track", "artist", "state", "n",
        "id", "timestamp", "durationInSeconds", "title", "location", "allDay", "cmd", "name", "number", "bat", "chg",
        "ring", "alarm", "s", "instr", "dist", "act", "eta",
    };
    span_t values[sizeof(names)/sizeof(names[0])] = {0};
    span_t key, value;
    const char *p = line + 4;
    chronvs_phone_field_result_t field;
    while ((field = chronvs_phone_next_field(&p, &key, &value)) == CHRONVS_FIELD_NEXT) {
        for (unsigned i = 0; i < sizeof(names)/sizeof(names[0]); ++i) {
            if (chronvs_phone_span_equal(key, names[i])) { values[i] = value; break; }
        }
    }
    if (field != CHRONVS_FIELD_END || strcmp(p, ")") || !values[TYPE].start) return false;
    *result = (chronvs_phone_feature_t){0};
    const span_t type = values[TYPE];
    if (chronvs_phone_span_equal(type, "\"alarm\"")) {
        result->kind = CHRONVS_PHONE_FEATURE_ALARMS;
        return parse_alarms(values[DATA], result->data.alarms);
    }
    if (chronvs_phone_span_equal(type, "\"weather\"")) {
        int32_t version = 1, humidity, condition;
        chronvs_weather_snapshot_t *s = &result->data.weather;
        if ((values[VERSION].start && !chronvs_phone_read_int(values[VERSION], &version)) || version != 1 ||
            !read_kelvin(values[TEMP], &s->temperature_c) || !read_kelvin(values[HIGH], &s->maximum_c) ||
            !read_kelvin(values[LOW], &s->minimum_c) || s->minimum_c > s->maximum_c ||
            !chronvs_phone_read_int(values[HUMIDITY], &humidity) || humidity < 0 || humidity > 100 ||
            !chronvs_phone_read_int(values[CODE], &condition) || weather_code(condition) < 0) return false;
        s->apparent_temperature_c = s->temperature_c;
        s->humidity_percent = humidity;
        s->weather_code = weather_code(condition);
        s->valid = s->from_phone = true;
        if (values[LOCATION].start)
            chronvs_phone_read_text(values[LOCATION], s->location, sizeof(s->location));
        result->kind = CHRONVS_PHONE_FEATURE_WEATHER;
        return true;
    }
    if (chronvs_phone_span_equal(type, "\"musicinfo\"")) {
        result->kind = CHRONVS_PHONE_FEATURE_TRACK;
        chronvs_phone_track_t *music = &result->data.music;
        if (values[TRACK].start) chronvs_phone_read_text(values[TRACK], music->track, sizeof(music->track));
        if (values[ARTIST].start) chronvs_phone_read_text(values[ARTIST], music->artist, sizeof(music->artist));
        return true;
    }
    if (chronvs_phone_span_equal(type, "\"musicstate\"") && values[STATE].start) {
        result->kind = CHRONVS_PHONE_FEATURE_PLAYING;
        result->data.active = chronvs_phone_span_equal(values[STATE], "\"play\"");
        return true;
    }
    if (chronvs_phone_span_equal(type, "\"calendar\"")) {
        /* description, calName, color and type are accepted but not stored. */
        chronvs_phone_event_t *event = &result->data.event;
        int32_t start, duration = 0;
        bool all_day = false;
        if (!chronvs_phone_read_int(values[ID], &event->id) ||
            !chronvs_phone_read_int(values[TIMESTAMP], &start) || start < 946684800 ||
            (values[DURATION].start && !chronvs_phone_read_int(values[DURATION], &duration)) ||
            duration < 0 || duration > 366 * 86400 ||
            (values[ALL_DAY].start && !flag(values[ALL_DAY], &all_day))) return false;
        event->start = (uint32_t)start;
        event->duration = (uint32_t)duration;
        event->all_day = all_day;
        if (values[TITLE].start) chronvs_phone_read_text(values[TITLE], event->title, sizeof(event->title));
        if (values[PLACE].start)
            chronvs_phone_read_text(values[PLACE], event->location, sizeof(event->location));
        if (!event->title[0]) strcpy(event->title, "Evento");
        result->kind = CHRONVS_PHONE_FEATURE_CALENDAR;
        return true;
    }
    if (chronvs_phone_span_equal(type, "\"force_calendar_sync_start\"")) {
        result->kind = CHRONVS_PHONE_FEATURE_CALENDAR_SYNC;
        return true;
    }
    if (chronvs_phone_span_equal(type, "\"calendar-\"")) {
        result->kind = CHRONVS_PHONE_FEATURE_CALENDAR_REMOVE;
        return chronvs_phone_read_int(values[ID], &result->data.id);
    }
    if (chronvs_phone_span_equal(type, "\"call\"") && values[COMMAND].start) {
        static const struct { const char *command; uint8_t state; } commands[] = {
            {"\"incoming\"", CHRONVS_CALL_INCOMING}, {"\"outgoing\"", CHRONVS_CALL_OUTGOING},
            {"\"start\"", CHRONVS_CALL_ACTIVE}, {"\"accept\"", CHRONVS_CALL_ACTIVE},
            {"\"end\"", CHRONVS_CALL_ENDED}, {"\"reject\"", CHRONVS_CALL_ENDED},
            {"\"ignore\"", CHRONVS_CALL_ENDED},
        };
        chronvs_phone_call_t *call = &result->data.call;
        for (unsigned i = 0; i < sizeof(commands) / sizeof(commands[0]); ++i)
            if (chronvs_phone_span_equal(values[COMMAND], commands[i].command)) call->state = commands[i].state;
        if (call->state == CHRONVS_CALL_NONE) return false;
        if (values[NAME].start) chronvs_phone_read_text(values[NAME], call->name, sizeof(call->name));
        if (values[NUMBER].start) chronvs_phone_read_text(values[NUMBER], call->number, sizeof(call->number));
        result->kind = CHRONVS_PHONE_FEATURE_CALL;
        return true;
    }
    if (chronvs_phone_span_equal(type, "\"chronvs-phone\"")) {
        chronvs_phone_status_t *status = &result->data.status;
        int32_t battery = -1, ringer = 0, alarm = 0;
        bool charging = false;
        if (values[BATTERY].start && !chronvs_phone_read_int(values[BATTERY], &battery)) return false;
        if (values[RINGER].start && !chronvs_phone_read_int(values[RINGER], &ringer)) return false;
        if (values[ALARM].start && !chronvs_phone_read_int(values[ALARM], &alarm)) return false;
        if (values[CHARGING].start && !flag(values[CHARGING], &charging)) return false;
        if (battery < -1 || battery > 100 || ringer < 0 || ringer > CHRONVS_RINGER_SILENT || alarm < 0) return false;
        *status = (chronvs_phone_status_t){(int8_t)battery, charging, (uint8_t)ringer, alarm};
        result->kind = CHRONVS_PHONE_FEATURE_STATUS;
        return true;
    }
    if (chronvs_phone_span_equal(type, "\"chronvs-nav\"")) {
        chronvs_phone_nav_t *nav = &result->data.nav;
        int32_t action = 0;
        if (values[ACTION].start && (!chronvs_phone_read_int(values[ACTION], &action) || action < 0 ||
                                     action > CHRONVS_NAV_LAST)) return false;
        nav->action = (uint8_t)action;
        if (values[INSTRUCTION].start)
            chronvs_phone_read_text(values[INSTRUCTION], nav->instruction, sizeof(nav->instruction));
        if (values[DISTANCE].start) chronvs_phone_read_text(values[DISTANCE], nav->distance, sizeof(nav->distance));
        if (values[ETA].start) chronvs_phone_read_text(values[ETA], nav->eta, sizeof(nav->eta));
        result->kind = CHRONVS_PHONE_FEATURE_NAV;
        return true;
    }
    if (chronvs_phone_span_equal(type, "\"chronvs-cam\"")) {
        static const char *const states[] = {
            [CHRONVS_CAMERA_OPEN] = "\"open\"", [CHRONVS_CAMERA_SHOT] = "\"shot\"",
            [CHRONVS_CAMERA_CLOSED] = "\"closed\"", [CHRONVS_CAMERA_ERROR] = "\"error\"",
        };
        for (unsigned i = CHRONVS_CAMERA_OPEN; i <= CHRONVS_CAMERA_ERROR; ++i) {
            if (values[SHOT].start && chronvs_phone_span_equal(values[SHOT], states[i])) {
                result->kind = CHRONVS_PHONE_FEATURE_CAMERA;
                result->data.id = (int32_t)i;
                return true;
            }
        }
        return false;
    }
    if (chronvs_phone_span_equal(type, "\"find\"")) {
        result->kind = CHRONVS_PHONE_FEATURE_FIND;
        return flag(values[FLAG], &result->data.active);
    }
    return false;
}

size_t chronvs_phone_calendar_sync_text(char *out, size_t capacity, const int32_t *ids, unsigned count) {
    int used = snprintf(out, capacity, "{\"t\":\"force_calendar_sync\",\"ids\":[");
    for (unsigned i = 0; used > 0 && (size_t)used < capacity && i < count; ++i)
        used += snprintf(out + used, capacity - (size_t)used, "%s%ld", i ? "," : "", (long)ids[i]);
    if (used > 0 && (size_t)used < capacity)
        used += snprintf(out + used, capacity - (size_t)used, "]}\r\n");
    return used > 0 && (size_t)used < capacity ? (size_t)used : 0;
}
