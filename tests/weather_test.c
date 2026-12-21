#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "services/weather_service.c"

/* Weather on the C3 arrives only from Gadgetbridge: accept, persist, reload. */
static unsigned char disk[128], staged[128];
static size_t disk_size, staged_size;
static bool fail_write, fail_commit;
static unsigned commits;

SemaphoreHandle_t xSemaphoreCreateMutex(void) { return calloc(1,sizeof(int)); }
int xSemaphoreTake(SemaphoreHandle_t mutex, TickType_t ticks) {
    (void)ticks; assert(!*(int *)mutex); *(int *)mutex=1; return pdTRUE;
}
int xSemaphoreGive(SemaphoreHandle_t mutex) { assert(*(int *)mutex); *(int *)mutex=0; return pdTRUE; }

int nvs_open(const char *space, int mode, nvs_handle_t *handle) {
    (void)mode; assert(!strcmp(space,"weather")); *handle=1; return ESP_OK;
}
int nvs_get_blob(nvs_handle_t handle, const char *key, void *out, size_t *size) {
    (void)handle; assert(!strcmp(key,"snapshot_v1"));
    if (!disk_size || *size<disk_size) return ESP_FAIL;
    memcpy(out,disk,disk_size); *size=disk_size; return ESP_OK;
}
int nvs_set_blob(nvs_handle_t handle, const char *key, const void *data, size_t size) {
    (void)handle; assert(!strcmp(key,"snapshot_v1") && size<=sizeof(staged));
    if (fail_write) return ESP_FAIL;
    memcpy(staged,data,size); staged_size=size; return ESP_OK;
}
int nvs_commit(nvs_handle_t handle) {
    (void)handle; if (fail_commit) return ESP_FAIL;
    memcpy(disk,staged,staged_size); disk_size=staged_size; ++commits; return ESP_OK;
}
void nvs_close(nvs_handle_t handle) { (void)handle; }

static void reboot(void) {
    free(lock); lock=NULL; initialized=pending=false; state=CHRONVS_WEATHER_IDLE;
    cached=(chronvs_weather_snapshot_t){0}; last_error="";
    assert(chronvs_weather_init());
}

static chronvs_weather_snapshot_t sample(void) {
    chronvs_time_t t={.year=26,.month=9,.day=10,.hour=12,.valid=true};
    return (chronvs_weather_snapshot_t){
        .temperature_c=23.4f, .apparent_temperature_c=24.0f, .minimum_c=17.0f, .maximum_c=28.0f,
        .humidity_percent=65, .weather_code=2, .updated_epoch=chronvs_weather_local_epoch(&t),
        .valid=true, .from_phone=true,
    };
}

static void data_tests(void) {
    chronvs_weather_snapshot_t value=sample();
    assert(chronvs_weather_snapshot_valid(&value));
    char text[80];
    chronvs_weather_age(&value,value.updated_epoch,text,sizeof(text)); assert(!strcmp(text,"Atualizado agora"));
    chronvs_weather_age(&value,value.updated_epoch+10800,text,sizeof(text)); assert(!strcmp(text,"Atualizado há 3 h"));
    chronvs_weather_age(&value,-1,text,sizeof(text)); assert(!strcmp(text,"Horário indisponível"));
    chronvs_time_t t={.year=0,.month=1,.day=1,.valid=true}; assert(chronvs_weather_local_epoch(&t)==946684800);
    t=(chronvs_time_t){.year=24,.month=2,.day=29,.valid=true}; assert(chronvs_weather_local_epoch(&t)>0);
    t.year=25; assert(chronvs_weather_local_epoch(&t)==-1);
    const int codes[]={0,1,2,3,45,48,51,53,55,56,57,61,63,65,66,67,71,73,75,77,80,81,82,85,86,95,96,99};
    for (unsigned i=0;i<sizeof(codes)/sizeof(*codes);++i) assert(chronvs_weather_condition(codes[i]));
    assert(!chronvs_weather_condition(4));
    chronvs_weather_snapshot_t bad=value; bad.humidity_percent=101; assert(!chronvs_weather_snapshot_valid(&bad));
    bad=value; bad.minimum_c=30; assert(!chronvs_weather_snapshot_valid(&bad));
    bad=value; bad.temperature_c=NAN; assert(!chronvs_weather_snapshot_valid(&bad));
    bad=value; bad.weather_code=4; assert(!chronvs_weather_snapshot_valid(&bad));
    bad=value; bad.updated_epoch=0; assert(!chronvs_weather_snapshot_valid(&bad));
}

int main(void) {
    data_tests();
    chronvs_weather_snapshot_t snapshot=sample(), out;
    assert(!chronvs_weather_accept_phone(&snapshot)); /* before init */
    reboot();
    assert(!chronvs_weather_get_snapshot(&out));
    chronvs_weather_snapshot_t bad=snapshot; bad.humidity_percent=200;
    assert(!chronvs_weather_accept_phone(&bad) && commits==0);
    assert(chronvs_weather_accept_phone(&snapshot) && commits==1);
    assert(chronvs_weather_state()==CHRONVS_WEATHER_SUCCESS);
    char error[80]; assert(chronvs_weather_take_result(&out,error,sizeof(error)) && !error[0]);
    assert(out.humidity_percent==65 && !chronvs_weather_take_result(NULL,NULL,0));
    reboot(); /* the reading survives a reboot */
    assert(chronvs_weather_get_snapshot(&out) && out.humidity_percent==65 && fabsf(out.temperature_c-23.4f)<0.01f);
    fail_write=true; snapshot.humidity_percent=70;
    assert(chronvs_weather_accept_phone(&snapshot) && commits==1); /* shown, not saved */
    assert(chronvs_weather_get_snapshot(&out) && out.humidity_percent==70);
    reboot(); assert(chronvs_weather_get_snapshot(&out) && out.humidity_percent==65);
    fail_write=false; fail_commit=true; assert(chronvs_weather_accept_phone(&snapshot) && commits==1);
    fail_commit=false;
    ((weather_record_t *)disk)->humidity=255; reboot(); assert(!chronvs_weather_get_snapshot(&out));
    ((weather_record_t *)disk)->humidity=65; ((weather_record_t *)disk)->version=2;
    reboot(); assert(!chronvs_weather_get_snapshot(&out));
    puts("Weather: phone readings, validation, cache/reboot and save failures passed");
    return 0;
}
