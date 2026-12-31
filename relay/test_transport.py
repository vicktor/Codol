"""Run firmware/main/voice.c against a deterministic, offline ESP-IDF transport."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


HEADERS = (
    "sdkconfig.h", "esp_crt_bundle.h", "esp_event.h", "esp_http_client.h", "esp_random.h",
    "esp_timer.h", "esp_netif.h", "esp_netif_sntp.h", "esp_wifi.h", "freertos/FreeRTOS.h",
    "freertos/event_groups.h",
)

STUB = r"""
#pragma once
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <assert.h>

typedef int esp_err_t;
enum { ESP_OK=0, ESP_FAIL=-1, ESP_ERR_INVALID_STATE=1, ESP_ERR_INVALID_ARG,
       ESP_ERR_NO_MEM, ESP_ERR_TIMEOUT, ESP_ERR_NOT_SUPPORTED, ESP_ERR_HTTP_EAGAIN=7 };
typedef void *EventGroupHandle_t;
typedef int esp_event_base_t;
typedef int wifi_init_config_t;
typedef struct { struct { unsigned char ssid[32], password[64]; struct {int authmode;} threshold; } sta; } wifi_config_t;
typedef int esp_sntp_config_t;
enum {IP_EVENT,IP_EVENT_STA_GOT_IP,WIFI_STORAGE_RAM,WIFI_MODE_STA,WIFI_AUTH_WPA2_PSK,WIFI_IF_STA,
      HTTP_EVENT_ON_HEADER,HTTP_METHOD_POST,esp_crt_bundle_attach,pdTRUE=1,pdFALSE=0};
#define WIFI_INIT_CONFIG_DEFAULT() 1
#define ESP_NETIF_SNTP_DEFAULT_CONFIG(s) 1
#define pdMS_TO_TICKS(t) (t)
static int ip, started, stopped, syncs, writes, reads, plays, cancel_at, fetches, status=200;
static int version=1, end=0, action=0;
static char approval[64],persona[16];
static const char *ticket="abcdef0123456789abcdef0123456789";
static int64_t clock_us;
static char options[32],session[33],url[260],mime[64];
static int length=13000;
static const char *dictation;
static int64_t esp_timer_get_time(void) {clock_us+=1000;return clock_us;}
static void esp_fill_random(void *p,size_t n) {memset(p,started,n);}
static EventGroupHandle_t xEventGroupCreate(void) {return &ip;}
static void xEventGroupSetBits(EventGroupHandle_t h,int mask){ip|=mask;}
static void xEventGroupClearBits(EventGroupHandle_t h,int mask){ip&=~mask;}
static int xEventGroupWaitBits(EventGroupHandle_t h,int mask,int clear,int all,int ticks) {return ip;}
static int esp_netif_init(void) {return ESP_OK;}
static int esp_event_loop_create_default(void) {return ESP_OK;}
static int esp_netif_create_default_wifi_sta(void) {return 1;}
static int esp_wifi_init(wifi_init_config_t *c) {return ESP_OK;}
static int esp_wifi_set_storage(int a) {return ESP_OK;}
static int esp_wifi_set_mode(int a) {return ESP_OK;}
static int esp_wifi_set_config(int a,wifi_config_t *c) {return ESP_OK;}
static int esp_event_handler_register(int a,int b,void (*cb)(void *,esp_event_base_t,int32_t,void *),void *p) {return ESP_OK;}
static int esp_wifi_start(void) {started++;reads=writes=fetches=plays=0; options[0]=session[0]=0;return ESP_OK;}
static int esp_wifi_stop(void) {stopped++;return ESP_OK;}
static int esp_wifi_connect(void) {ip=1;return ESP_OK;}
static int esp_netif_sntp_init(esp_sntp_config_t *a) {syncs++;return ESP_OK;}
static int esp_netif_sntp_sync_wait(int t) {return ESP_OK;}
static void esp_netif_sntp_deinit(void) {}

typedef struct {int event_id; const char *header_key,*header_value;void *user_data;} esp_http_client_event_t;
typedef struct {
    int (*event_handler)(esp_http_client_event_t *);
    const char *url;
    void *user_data;
    int method,timeout_ms,crt_bundle_attach,disable_auto_redirect;
} esp_http_client_config_t;
typedef esp_http_client_config_t *esp_http_client_handle_t;
static esp_http_client_handle_t esp_http_client_init(esp_http_client_config_t *cfg) {
    strcpy(url,cfg->url);
    assert(cfg->disable_auto_redirect);
    return cfg;
}
static int esp_http_client_set_header(esp_http_client_handle_t c,const char *k,const char *v) {
    if(!strcmp(k,"X-Codol-Persona")) strcpy(persona,v);
    if(!strcmp(k,"X-Codol-Options")) strcpy(options,v);
    if(!strcmp(k,"X-Codol-Context")) strcpy(session,v);
    if(!strcmp(k,"Content-Type")) strcpy(mime,v);
    return ESP_OK;
}
static int esp_http_client_open(esp_http_client_handle_t c,int n) {return ESP_OK;}
static int esp_http_client_write(esp_http_client_handle_t c,const char *p,int n) {
    if(!strcmp(mime,"application/json")) {
        assert((unsigned)n<sizeof approval);
        memcpy(approval,p,n);
        approval[n]=0;
    }
    writes++;assert(n<=4096);return n<1024?n:1024;
}
static int esp_http_client_set_timeout_ms(esp_http_client_handle_t c,int t){return ESP_OK;}
static void header(esp_http_client_handle_t c,const char *k,const char *v) {
    esp_http_client_event_t event={HTTP_EVENT_ON_HEADER,k,v,c->user_data};
    assert(c->event_handler(&event)==ESP_OK);
}
static int64_t esp_http_client_fetch_headers(esp_http_client_handle_t c){
    if(!fetches++ && options[0]) return -ESP_ERR_HTTP_EAGAIN;
    header(c,"Content-Type",dictation?"text/plain; charset=us-ascii":"application/octet-stream");
    for(int i=0;i<version;i++) header(c,"X-Codol-OS","2");
    if(end) header(c,"X-Codol-End","1");
    if(action) {
        header(c,"X-Codol-Action",ticket);
        header(c,"X-Codol-Preview",action==3?"HIDDEN<>":"ENCENDER SALON");
        header(c,"X-Codol-Kind",action==4?"memory":"light");
        if(action==2) header(c,"X-Codol-Action",ticket);
    }
    header(c,"X-Codol-Day","03,01,1840,0");
    header(c,"X-Codol-Gesture","hug");
    return length;
}
static int esp_http_client_get_status_code(esp_http_client_handle_t c){return status;}
static int esp_http_client_read(esp_http_client_handle_t c,char *s,int n){
    if(n>333) n=333;
    assert(reads+n<=length);
    if(dictation) memcpy(s,dictation+reads,n);
    else for(int i=0;i<n;i++) s[i]=(char)(reads+i);
    reads+=n;
    return n;
}
static void esp_http_client_close(esp_http_client_handle_t c) {}
static void esp_http_client_cleanup(esp_http_client_handle_t c) {}
"""

CHECK = r"""
#include "voice.c"
settings175_t settings175={.ssid="test",.password="test-test",.url="https://test.invalid/api/voice",
                           .token="12345678901234567890123456789012"};
char auth175[136]="Bearer test";
static int16_t input[4000],output[16000];
static int play(const int16_t *p,size_t frames,bool first,bool last) {
    assert(first==(plays==0) && last==(reads==length));
    assert(frames<=3200 && frames>0 && p==output+3200*plays);
    assert(stopped==started-1);
    plays++;
    return ESP_OK;
}
static bool cancel(void) {return cancel_at && plays>=cancel_at;}
int main(void) {
    voice_options_t opt={.provider=1,.voice=10,.style=3,.followup=true,.play=play,.cancel=cancel};
    size_t cap=16000;
    enum pelusa_gesture hint;
    assert(voice_turn(input,4000,output,&cap,&hint,&opt)==ESP_OK);
    assert(!strcmp(url,settings175.url) && !strcmp(options,"1,10,3,0"));
    assert(!strcmp(mime,"application/vnd.codol.pcm-v2"));
    assert(!voice_goodbye() && voice_latency_ms()>0 && voice_http_status()==200);
    assert(plays==3 && cap==6500 && hint==PELUSA_ABRAZO && syncs==1 && writes==8);
    for(int i=0;i<length;i++) assert(((char *)output)[i]==(char)i);
    char id[33];strcpy(id,session);
    assert(strlen(id)==32);
    end=1;
    assert(voice_turn(input,4000,output,&cap,NULL,&opt)==ESP_OK && voice_goodbye());
    assert(!strcmp(id,session) && syncs==1);
    end=0;
    assert(voice_turn(input,4000,output,&cap,NULL,&opt)==ESP_OK && strcmp(id,session));
    plays=0;cancel_at=1;
    assert(voice_turn(input,4000,output,&cap,NULL,&opt)==ESP_ERR_INVALID_STATE);
    assert(!strcmp(voice_phase(),"CANCEL") && plays==1 && reads==6400);
    cancel_at=0;
    opt.personal=VOICE_CALENDAR;
    assert(voice_turn(input,4000,output,&cap,NULL,&opt)==ESP_OK && !session[0]);
    voice_day_t d;
    assert(voice_digest(output,&cap,&d,&opt)==ESP_OK);
    assert(d.valid && d.events==3 && !writes && !plays && !strcmp(url,"https://test.invalid/api/summary"));
    opt.personal=0;
    assert(voice_digest(output,&cap,&d,&opt)==ESP_ERR_NOT_SUPPORTED && !d.valid);
    for(version=0;version<=2;version+=2) {
        assert(voice_turn(input,4000,output,&cap,NULL,&opt)!=ESP_OK && !plays);
    }
    version=1;
    length=111;
    assert(voice_turn(input,4000,output,&cap,NULL,&opt)!=ESP_OK && !plays);
    length=13000;
    status=401;
    assert(voice_turn(input,4000,output,&cap,NULL,&opt)==ESP_ERR_INVALID_STATE);
    assert(voice_http_status()==401 && !plays);
    status=200;
    opt.play=NULL;
    opt.followup=false;
    assert(voice_turn(input,4000,output,&cap,NULL,&opt)==ESP_OK && !plays && !session[0]);
    dictation="Nota uno";length=8;
    char note[VOICE_DICTATION_BYTES+1];
    assert(voice_dictate(input,4000,note,sizeof note,&opt)==ESP_OK);
    assert(!strcmp(note,dictation) && !strcmp(url,"https://test.invalid/api/dictate"));
    assert(voice_dictate(input,4000,note,8,&opt)!=ESP_OK && !note[0]);
    dictation="Nota\nuno";
    assert(voice_dictate(input,4000,note,sizeof note,&opt)!=ESP_OK && !note[0]);
    dictation=NULL;length=100;
    assert(voice_query(input,4000,output,&cap)==ESP_OK && cap==50);
    assert(!strcmp(mime,"application/octet-stream") && !options[0] && !session[0]);
    voice_action_t a={0};
    opt=(voice_options_t){.assistant=true,.persona=2,.action=&a};
    version=1; action=1;
    assert(voice_turn(input,4000,output,&cap,&hint,&opt)==ESP_OK);
    assert(!strcmp(a.id,ticket) && !strcmp(persona,"xispa"));
    for(action=2;action<=4;action++) {
        assert(voice_turn(input,4000,output,&cap,&hint,&opt)==ESP_OK && !*a.id);
    }
    action=0; dictation="ENCENDIDA"; length=9; version=0;
    char result[109];
    assert(voice_approve("x",result,&opt)==ESP_ERR_INVALID_ARG);
    assert(voice_approve(ticket,result,&opt)==ESP_OK && !strcmp(result,"ENCENDIDA"));
    assert(!strcmp(url,"https://test.invalid/api/v3/device"));
    assert(!strcmp(approval,"{\"id\":\"abcdef0123456789abcdef0123456789\",\"accept\":true}"));
    status=404;
    assert(voice_approve(ticket,result,&opt)!=ESP_OK && !result[0]);
    assert(started==stopped);
}
"""


@unittest.skipUnless(shutil.which("cc"),"Requires a C compiler")
class Transport(unittest.TestCase):
    def test_device_contract(self):
        root=Path(__file__).resolve().parents[1]
        with tempfile.TemporaryDirectory() as tmp:
            d=Path(tmp)
            (d/"freertos").mkdir()
            (d/"esp_err.h").write_text(STUB)
            for name in HEADERS:
                (d/name).touch()
            (d/"test.c").write_text(CHECK)
            subprocess.run(["cc","-std=c11","-O2","-Wall","-Wextra","-Werror","-Wno-unused-parameter",
                            "-DCODOL_RUNTIME_VOICE=1","-I",d,"-I",root/"firmware/main",
                            "-I",root/"amoled175/main",d/"test.c","-o",d/"check"],check=True)
            subprocess.run([d/"check"],check=True,timeout=10)


if __name__=="__main__":
    unittest.main()
