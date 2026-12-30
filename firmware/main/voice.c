#include "sdkconfig.h"
#include "voice.h"
#include <string.h>

enum pelusa_gesture voice_gesture_parse(const char *header) {
    static const struct { const char *code; enum pelusa_gesture gesture; } allowed[]={
        {"hug",PELUSA_ABRAZO}, {"celebrate",PELUSA_FELICITAR},
        {"birthday",PELUSA_CUMPLEANOS}, {"doubt",PELUSA_DUDA},
        {"mail",PELUSA_CORREO}, {"calendar",PELUSA_CALENDARIO},
        {"question",PELUSA_PREGUNTAR}
    };
    if(header) for(size_t i=0;i<sizeof allowed/sizeof allowed[0];i++)
        if(!strcmp(header,allowed[i].code)) return allowed[i].gesture;
    return PELUSA_GESTURES;
}

esp_err_t voice_query(const int16_t *in,size_t n,int16_t *out,size_t *max) {
    return voice_query_gesture(in,n,out,max,NULL);
}

static unsigned pair_value(const char *s) {
    if(s[0]<'0' || s[0]>'9' || s[1]<'0' || s[1]>'9') return 100;
    return (unsigned)((s[0]-'0')*10+s[1]-'0');
}
bool voice_day_parse(const char *s,voice_day_t *day) {
    if(!day) return false;
    *day=(voice_day_t){.first="----"};
    if(!s || strlen(s)!=12 || s[2]!=',' || s[5]!=',' || s[10]!=',' ||
       (s[11]!='0' && s[11]!='1')) return false;
    unsigned events=pair_value(s),emails=pair_value(s+3);
    if(events>20 || emails>20) return false;
    if(events) {
        if(pair_value(s+6)>23 || pair_value(s+8)>59) return false;
    } else if(memcmp(s+6,"----",4)) return false;
    day->events=events;
    day->emails=emails;
    memcpy(day->first,s+6,4);
    day->partial=s[11]=='1';
    day->valid=true;
    return true;
}

#if CONFIG_CODOL_VOICE || defined(CODOL_RUNTIME_VOICE)
#ifdef CODOL_RUNTIME_VOICE
#include "settings175.h"
#define CONFIG_CODOL_WIFI_SSID settings175.ssid
#define CONFIG_CODOL_WIFI_PASSWORD settings175.password
#define CONFIG_CODOL_RELAY_URL settings175.url
#define CONFIG_CODOL_RELAY_TOKEN settings175.token
#define VOICE_AUTH auth175
#else
#define VOICE_AUTH "Bearer " CONFIG_CODOL_RELAY_TOKEN
#endif
#include <stdio.h>
#include <strings.h>
#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_http_client.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"

static EventGroupHandle_t network;
static bool initialized;
static void ip_ready(void *arg,esp_event_base_t base,int32_t id,void *data) {
    (void)arg; (void)base; (void)id; (void)data;
    xEventGroupSetBits(network,1);
}
static esp_err_t init_network(void) {
    if(initialized) return ESP_OK;
    if(network) return ESP_ERR_INVALID_STATE;
    network=xEventGroupCreate();
    if(!network) return ESP_ERR_NO_MEM;
    esp_err_t e=esp_netif_init();
    if(e!=ESP_OK) return e;
    if((e=esp_event_loop_create_default())!=ESP_OK) return e;
    if(!esp_netif_create_default_wifi_sta()) return ESP_FAIL;
    wifi_init_config_t init=WIFI_INIT_CONFIG_DEFAULT();
    if((e=esp_wifi_init(&init))!=ESP_OK) return e;
    if((e=esp_wifi_set_storage(WIFI_STORAGE_RAM))!=ESP_OK) return e;
    if((e=esp_wifi_set_mode(WIFI_MODE_STA))!=ESP_OK) return e;
    wifi_config_t conf={0};
    conf.sta.threshold.authmode=WIFI_AUTH_WPA2_PSK;
    size_t n=strlen(CONFIG_CODOL_WIFI_SSID),m=strlen(CONFIG_CODOL_WIFI_PASSWORD);
    if(!n||n>sizeof(conf.sta.ssid)||m<8||m>sizeof(conf.sta.password)) return ESP_ERR_INVALID_ARG;
    memcpy(conf.sta.ssid,CONFIG_CODOL_WIFI_SSID,n);
    memcpy(conf.sta.password,CONFIG_CODOL_WIFI_PASSWORD,m);
    if((e=esp_wifi_set_config(WIFI_IF_STA,&conf))!=ESP_OK) return e;
    if((e=esp_event_handler_register(IP_EVENT,IP_EVENT_STA_GOT_IP,ip_ready,NULL))!=ESP_OK) return e;
    initialized=true;
    return ESP_OK;
}
typedef struct {
    bool pcm, day_seen, gesture_seen;
    voice_day_t day;
    enum pelusa_gesture gesture;
} voice_headers_t;
static esp_err_t http_event(esp_http_client_event_t *e) {
    if(e->event_id!=HTTP_EVENT_ON_HEADER || !e->header_key) return ESP_OK;
    voice_headers_t *h=e->user_data;
    if(!strcasecmp(e->header_key,"Content-Type"))
        h->pcm=e->header_value && !strcasecmp(e->header_value,"application/octet-stream");
    if(!strcasecmp(e->header_key,"X-Codol-Day")) {
        voice_day_parse(h->day_seen?NULL:e->header_value,&h->day);
        h->day_seen=true;
    }
    if(!strcasecmp(e->header_key,"X-Codol-Gesture")) {
        h->gesture=voice_gesture_parse(h->gesture_seen?NULL:e->header_value);
        h->gesture_seen=true;
    }
    return ESP_OK;
}
static esp_err_t post_audio(const char *url,const int16_t *in,size_t samples,int16_t *out,
                            size_t *max,voice_day_t *day,enum pelusa_gesture *gesture) {
    voice_headers_t headers={.gesture=PELUSA_GESTURES,.gesture_seen=gesture==NULL};
    esp_http_client_config_t cfg={.event_handler=http_event,.user_data=&headers,
        .url=url,.method=HTTP_METHOD_POST,.timeout_ms=30000,
        .crt_bundle_attach=esp_crt_bundle_attach,.disable_auto_redirect=true
    };
    esp_http_client_handle_t c=esp_http_client_init(&cfg);
    if(!c) return ESP_ERR_NO_MEM;
    esp_err_t err=ESP_FAIL;
    if(esp_http_client_set_header(c,"Authorization",VOICE_AUTH)!=ESP_OK ||
       esp_http_client_set_header(c,"Content-Type","application/octet-stream")!=ESP_OK ||
       (!samples && esp_http_client_set_header(c,"Content-Length","0")!=ESP_OK) ||
       esp_http_client_open(c,(int)samples*2)!=ESP_OK) goto done;
    for(size_t offset=0;offset<samples*2;) {
        int n=esp_http_client_write(c,((const char *)in)+offset,(int)(samples*2-offset));
        if(n<=0) goto done;
        offset+=n;
    }
    int64_t len=esp_http_client_fetch_headers(c);
    if(len<0) {
        if(len==-ESP_ERR_HTTP_EAGAIN) err=ESP_ERR_TIMEOUT;
        goto done;
    }
    switch(esp_http_client_get_status_code(c)) {
        case 200: break;
        case 401: err=ESP_ERR_INVALID_STATE; goto done;
        case 403: case 404: err=ESP_ERR_NOT_SUPPORTED; goto done;
        case 408: case 504: err=ESP_ERR_TIMEOUT; goto done;
        default: goto done;
    }
    if(!len || len%2 || len>640000 || len>(int64_t)*max*2) goto done;
    if(!headers.pcm) goto done;
    for(int got=0;got<len;) {
        int n=esp_http_client_read(c,(char *)out+got,(int)len-got);
        if(n==-ESP_ERR_HTTP_EAGAIN) { err=ESP_ERR_TIMEOUT; goto done; }
        if(n<=0) goto done;
        got+=n;
    }
    *max=(size_t)len/2;
    if(day && headers.day.valid) *day=headers.day;
    if(gesture) *gesture=headers.gesture;
    err=ESP_OK;
done:
    esp_http_client_close(c);
    esp_http_client_cleanup(c);
    return err;
}
static esp_err_t request(const char *url,const int16_t *in,size_t n,int16_t *out,
                         size_t *max,voice_day_t *day,enum pelusa_gesture *gesture) {
    if(!out||!max||!*max || strncmp(url,"https://",8) ||
       strlen(CONFIG_CODOL_RELAY_TOKEN)<32 || strpbrk(CONFIG_CODOL_RELAY_TOKEN,"\r\n"))
        return ESP_ERR_INVALID_ARG;
    esp_err_t err=init_network();
    if(err!=ESP_OK) return err;
    xEventGroupClearBits(network,1);
    if((err=esp_wifi_start())!=ESP_OK) return err;
    err=esp_wifi_connect();
    if(err==ESP_OK && !(xEventGroupWaitBits(network,1,pdTRUE,pdFALSE,pdMS_TO_TICKS(12000))&1))
        err=ESP_ERR_TIMEOUT;
    if(err==ESP_OK) {
        esp_sntp_config_t cfg=ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
        err=esp_netif_sntp_init(&cfg);
        if(err==ESP_OK) {
            err=esp_netif_sntp_sync_wait(pdMS_TO_TICKS(9000));
            esp_netif_sntp_deinit();
        }
    }
    if(err==ESP_OK) err=post_audio(url,in,n,out,max,day,gesture);
    esp_wifi_stop();
    return err;
}
esp_err_t voice_query_gesture(const int16_t *in,size_t n,int16_t *out,size_t *max,enum pelusa_gesture *gesture) {
    if(gesture) *gesture=PELUSA_GESTURES;
    if(!in || n<4000 || n>128000) return ESP_ERR_INVALID_ARG;
    return request(CONFIG_CODOL_RELAY_URL,in,n,out,max,NULL,gesture);
}
esp_err_t voice_summary(int16_t *out,size_t *max,voice_day_t *day) {
    if(day) *day=(voice_day_t){.first="----"};
    /* Preserve any reverse-proxy prefix and use exactly the same origin. */
    const char *base=CONFIG_CODOL_RELAY_URL;
    const char *tail=strrchr(base,'/');
    char url[256];
    if(!tail || (size_t)(tail-base)<=8 || strcmp(tail,"/voice") || strpbrk(base,"?#@\r\n") ||
       (size_t)(tail-base)>sizeof url-sizeof "/summary") return ESP_ERR_INVALID_ARG;
    memcpy(url,base,(size_t)(tail-base));
    memcpy(url+(tail-base),"/summary",sizeof "/summary");
    return request(url,NULL,0,out,max,day,NULL);
}
#else
esp_err_t voice_query_gesture(const int16_t *in,size_t n,int16_t *out,size_t *max,enum pelusa_gesture *gesture) {
    if(gesture) *gesture=PELUSA_GESTURES;
    (void)in;(void)n;(void)out;(void)max;
    return ESP_ERR_NOT_SUPPORTED;
}
esp_err_t voice_summary(int16_t *out,size_t *max,voice_day_t *day) {
    if(day) *day=(voice_day_t){.first="----"};
    (void)out;(void)max;
    return ESP_ERR_NOT_SUPPORTED;
}
#endif
