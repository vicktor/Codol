#include "report02.h"
#include "voice.h"
#include "esp_app_desc.h"
#include "esp_attr.h"
#include "esp_rom_crc.h"
#include "esp_wifi.h"
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

/* Keep a strict allowlist. In particular, never persist the OS struct,
 * credentials, identifiers, audio, text, pointers or an AP record. */
#define REPORT_MAGIC UINT32_C(0x43525032)
enum { REPORT_SCHEMA=2 };
typedef struct {
    uint32_t schema, bytes;
    uint32_t probes, screen_wakes, sleep_sec, active_sec;
    uint32_t usb, charging, linked, muted, online;
    int32_t battery;
    uint32_t heap_kb, psram_kb, flash_kb, uptime_sec, frames, fps10, reset, wake;
    uint32_t latency_ms, phase, http_status, noise, energy, mic_a, mic_b, score, hits, attempts;
    uint32_t touch, imu, temp_valid, gyro_valid;
    int32_t tilt_x, tilt_y, temp10, x, y, gyro_x, gyro_y, gyro_z;
} sample_t;
static RTC_NOINIT_ATTR volatile struct {
    uint32_t magic, crc;
    sample_t data;
} saved;
static sample_t session;
static bool valid;
static const char *const phases[]={"IDLE","WIFI","CLOCK","HTTPS","RELAY","PLAY","DONE","CANCEL"};
enum { PHASE_COUNT=sizeof phases / sizeof phases[0] };

static uint32_t checksum(const sample_t *s) {
    return esp_rom_crc32_le(0,(const uint8_t *)s,sizeof *s);
}

void report02_capture(const os175_t *o,uint32_t probes,uint32_t screen_wakes,
                      uint32_t sleep_seconds,uint32_t active_seconds) {
    saved.magic=0;
    const os175_diag_t *d=&o->diag;
    const char *name=voice_phase();
    unsigned phase=0;
    while(phase<PHASE_COUNT && strcmp(name,phases[phase])) ++phase;
    sample_t s={
        .schema=REPORT_SCHEMA,.bytes=sizeof s,
        .probes=probes,.screen_wakes=screen_wakes,.sleep_sec=sleep_seconds,.active_sec=active_seconds,
        .usb=o->usb,.charging=o->charging,.battery=o->battery,.linked=o->linked,.muted=o->muted,.online=o->online,
        .heap_kb=d->heap_kb,.psram_kb=d->psram_kb,.flash_kb=d->flash_kb,.uptime_sec=d->uptime_sec,
        .frames=d->frames,.fps10=d->fps10,.reset=d->reset,.wake=d->wake,
        .latency_ms=d->latency_ms,.phase=phase,.http_status=(uint32_t)voice_http_status(),
        .noise=d->noise,.energy=d->energy,.mic_a=d->mic_a,.mic_b=d->mic_b,.score=d->score,
        .hits=d->hits,.attempts=d->attempts,.touch=d->touch,.imu=d->imu,.temp_valid=d->temp_valid,
        .gyro_valid=d->gyro_valid,.tilt_x=d->tilt_x,.tilt_y=d->tilt_y,.temp10=d->temp10,
        .x=d->x,.y=d->y,.gyro_x=d->gyro_x,.gyro_y=d->gyro_y,.gyro_z=d->gyro_z
    };
    saved.data=s;
    saved.crc=checksum(&s);
    saved.magic=REPORT_MAGIC;
}

void report02_load(bool maintenance) {
    valid=false;
    if(saved.magic!=REPORT_MAGIC) return;
    saved.magic=0;
    if(!maintenance) return;
    session=saved.data;
    valid=session.schema==REPORT_SCHEMA && session.bytes==sizeof session && checksum(&session)==saved.crc;
}

/* Every key and string is an internal literal or a validated build tag.
 * This keeps response size bounded without a heap allocation per field. */
typedef struct { char *out; size_t left; } writer_t;

static void put(writer_t *w,const char *key,const char *json) {
    if(!w->left) return;
    int n=snprintf(w->out,w->left,",\"%s\":%s",key,json);
    if(n<0 || (size_t)n>=w->left) { w->left=0; return; }
    w->out+=n;
    w->left-=n;
}
static void number(writer_t *w,const char *key,int64_t n,bool available) {
    if(!available) { put(w,key,"null"); return; }
    char value[24];
    snprintf(value,sizeof value,"%" PRId64,n);
    put(w,key,value);
}
static void tag(writer_t *w,const char *key,const char *s) {
    const char *safe="0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ._+-";
    char value[36];
    if(!s || !*s || strlen(s)>32 || s[strspn(s,safe)]) { put(w,key,"null"); return; }
    snprintf(value,sizeof value,"\"%.32s\"",s);
    put(w,key,value);
}

bool report02_json(char *body,size_t capacity) {
    int n=snprintf(body,capacity,"{\"schema\":%d",REPORT_SCHEMA);
    if(n<0 || (size_t)n>=capacity) return false;
    writer_t w={body+n,capacity-n};
    char version[33]={0};
    memcpy(version,esp_app_get_description()->version,sizeof version-1);
    tag(&w,"firmware",version);
    wifi_ap_record_t ap={0};
    bool wifi=esp_wifi_sta_get_ap_info(&ap)==ESP_OK;
    number(&w,"rssiDbm",ap.rssi,wifi && ap.rssi<0);
    if(!valid) {
        put(&w,"session","null");
    } else {
        const sample_t *s=&session;
        put(&w,"session",s->usb?"{\"usb\":true":"{\"usb\":false");
        bool battery=s->battery>=0 && s->battery<=100;
        number(&w,"batteryPct",s->battery,battery);
        put(&w,"charging",!battery?"null":s->charging?"true":"false");
        number(&w,"probes",s->probes,true);
        number(&w,"screenWakes",s->screen_wakes,true);
        number(&w,"sleepSec",s->sleep_sec,true);
        number(&w,"activeSec",s->active_sec,true);
        number(&w,"uptimeSec",s->uptime_sec,true);
        number(&w,"resetCode",s->reset,s->reset!=0);
        number(&w,"wakeCode",s->wake,s->wake!=0);
        number(&w,"heapKiB",s->heap_kb,s->heap_kb!=0);
        number(&w,"psramKiB",s->psram_kb,s->psram_kb!=0);
        number(&w,"flashKiB",s->flash_kb,s->flash_kb!=0);
        number(&w,"chipC10",s->temp10,s->temp_valid);
        number(&w,"frames",s->frames,true);
        number(&w,"fps10",s->fps10,s->fps10!=0);
        put(&w,"touch",s->touch?"true":"false");
        number(&w,"touchX",s->x,s->touch);
        number(&w,"touchY",s->y,s->touch);
        number(&w,"tiltXmg",s->tilt_x,s->imu);
        number(&w,"tiltYmg",s->tilt_y,s->imu);
        number(&w,"gyroXdps",s->gyro_x,s->gyro_valid);
        number(&w,"gyroYdps",s->gyro_y,s->gyro_valid);
        number(&w,"gyroZdps",s->gyro_z,s->gyro_valid);
        put(&w,"linked",s->linked?"true":"false");
        put(&w,"voiceConfigured",s->online?"true":"false");
        put(&w,"muted",s->muted?"true":"false");
        tag(&w,"voicePhase",s->phase<PHASE_COUNT?phases[s->phase]:NULL);
        number(&w,"httpStatus",s->http_status,s->http_status>=100 && s->http_status<=599);
        number(&w,"latencyMs",s->latency_ms,s->latency_ms!=0);
        number(&w,"noisePct",s->noise,s->noise!=0);
        number(&w,"energyPct",s->energy,s->energy!=0);
        number(&w,"micAPct",s->mic_a,s->mic_a!=0);
        number(&w,"micBPct",s->mic_b,s->mic_b!=0);
        number(&w,"scorePct",s->score,s->score!=0);
        number(&w,"hits",s->hits,true);
        number(&w,"attempts",s->attempts,true);
    }
    const char *end=valid?"}}":"}";
    if(w.left<=strlen(end)) return false;
    strcpy(w.out,end);
    return true;
}
