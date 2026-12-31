#include "sdkconfig.h"
#include "voice.h"
#include <string.h>

/* Only the main task owns this state. No NVS writes or background timer. */
static char context_id[33];
static bool goodbye;
static uint32_t first_ms;
static int http_status;
static const char *phase="IDLE";
void voice_forget(void) { memset(context_id,0,sizeof context_id); goodbye=false; }
bool voice_goodbye(void) { return goodbye; }
uint32_t voice_latency_ms(void) { return first_ms; }
int voice_http_status(void) { return http_status; }
const char *voice_phase(void) { return phase; }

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
#include "esp_random.h"
#include "esp_timer.h"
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
    bool pcm, text, day_seen, gesture_seen, goodbye, end_seen, v2, version_seen, type_seen;
    voice_day_t day;
    enum pelusa_gesture gesture;
    voice_action_t action;
    unsigned seen;
} voice_headers_t;
static bool action_id(const char *s) {
    return s && strlen(s)==32 && strspn(s,"0123456789abcdef")==32;
}
static bool visible_text(const char *s) {
    return s && *s && strspn(s,"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 .,:?!/@+%*-")==strlen(s)
        && s[strspn(s," ")]!=0;
}
static bool valid_action(const voice_headers_t *h,const voice_options_t *o) {
    const char *k=h->action.kind;
    return h->seen==7 && action_id(h->action.id) && visible_text(h->action.preview) &&
        (!strcmp(k,"light") || !strcmp(k,"cover") || !strcmp(k,"climate") ||
         !strcmp(k,"reminder") || (o->memory && o->personal && !strcmp(k,"memory")));
}
static void field(voice_headers_t *h,unsigned bit,char *to,size_t cap,const char *s) {
    if((h->seen&bit) || !s || !*s || strlen(s)>=cap) h->seen|=8;
    else { h->seen|=bit; strcpy(to,s); }
}
static esp_err_t http_event(esp_http_client_event_t *e) {
    if(e->event_id!=HTTP_EVENT_ON_HEADER || !e->header_key) return ESP_OK;
    voice_headers_t *h=e->user_data;
    if(!strcasecmp(e->header_key,"X-Codol-Action"))
        field(h,1,h->action.id,sizeof h->action.id,e->header_value);
    if(!strcasecmp(e->header_key,"X-Codol-Preview"))
        field(h,2,h->action.preview,sizeof h->action.preview,e->header_value);
    if(!strcasecmp(e->header_key,"X-Codol-Kind"))
        field(h,4,h->action.kind,sizeof h->action.kind,e->header_value);
    if(!strcasecmp(e->header_key,"Content-Type")) {
        h->pcm=!h->type_seen && e->header_value && !strcasecmp(e->header_value,"application/octet-stream");
        h->text=!h->type_seen && e->header_value && !strcasecmp(e->header_value,"text/plain; charset=us-ascii");
        h->type_seen=true;
    }
    if(!strcasecmp(e->header_key,"X-Codol-OS")) {
        h->v2=!h->version_seen && e->header_value && !strcmp(e->header_value,"2");
        h->version_seen=true;
    }
    if(!strcasecmp(e->header_key,"X-Codol-End")) {
        h->goodbye=!h->end_seen && e->header_value && !strcmp(e->header_value,"1");
        h->end_seen=true;
    }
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
enum route { TURN, DIGEST, DICTATE, APPROVE };
static bool cancelled(const voice_options_t *opt) {
    if(!opt || !opt->cancel || !opt->cancel()) return false;
    phase="CANCEL";
    return true;
}
static bool options_valid(const voice_options_t *opt) {
    return opt && opt->persona<4 && opt->provider<=2 && opt->style<=3 && opt->personal<=3 &&
           opt->voice<=(opt->provider==1?10:opt->provider==2?30:0);
}
static bool set_v2(esp_http_client_handle_t c,enum route route,const voice_options_t *opt) {
    char settings[20];
    snprintf(settings,sizeof settings,"%u,%u,%u,%u",(unsigned)opt->provider,(unsigned)opt->voice,
             (unsigned)opt->style,route==DICTATE?0u:(unsigned)opt->personal);
    if(esp_http_client_set_header(c,"X-Codol-OS","2")!=ESP_OK ||
       esp_http_client_set_header(c,"X-Codol-Options",settings)!=ESP_OK) return false;
    if(route==TURN && opt->assistant) {
        static const char *const names[]={"pelusa","brisa","xispa","savi"};
        if(esp_http_client_set_header(c,"X-Codol-Assistant","3")!=ESP_OK ||
           esp_http_client_set_header(c,"X-Codol-Persona",names[opt->persona])!=ESP_OK ||
           (opt->memory && opt->personal && esp_http_client_set_header(c,"X-Codol-Memory","1")!=ESP_OK))
            return false;
    }
    if(route!=TURN || !opt->followup || opt->personal) return true;
    if(!context_id[0]) {
        /* Generate a new handle only while Wi-Fi is active. Never disclose
         * a MAC address or a user's name in the protocol. */
        static const char digits[]="0123456789abcdef";
        uint8_t bytes[16];
        esp_fill_random(bytes,sizeof bytes);
        for(unsigned i=0;i<sizeof bytes;i++) {
            context_id[i*2]=digits[bytes[i]>>4];
            context_id[i*2+1]=digits[bytes[i]&15];
        }
    }
    return esp_http_client_set_header(c,"X-Codol-Context",context_id)==ESP_OK;
}
static esp_err_t post_audio(const char *url,enum route route,const void *in,size_t samples,
                            void *out,size_t *max,voice_day_t *day,enum pelusa_gesture *gesture,
                            const voice_options_t *opt,int64_t started) {
    size_t bytes=route==APPROVE?samples:samples*2;
    bool streaming=route==TURN && opt && opt->play;
    voice_headers_t headers={.gesture=PELUSA_GESTURES,.gesture_seen=gesture==NULL};
    esp_http_client_config_t cfg={.event_handler=http_event,.user_data=&headers,
        .url=url,.method=HTTP_METHOD_POST,.timeout_ms=opt?8000:30000,
        .crt_bundle_attach=esp_crt_bundle_attach,.disable_auto_redirect=true
    };
    phase="HTTPS";
    esp_http_client_handle_t c=esp_http_client_init(&cfg);
    if(!c) return ESP_ERR_NO_MEM;
    esp_err_t err=ESP_FAIL;
    if(esp_http_client_set_header(c,"Authorization",VOICE_AUTH)!=ESP_OK ||
       esp_http_client_set_header(c,"Content-Type",route==APPROVE?"application/json":opt?"application/vnd.codol.pcm-v2":"application/octet-stream")!=ESP_OK ||
       (opt && route!=APPROVE && !set_v2(c,route,opt)) ||
       (!samples && esp_http_client_set_header(c,"Content-Length","0")!=ESP_OK) ||
       esp_http_client_open(c,(int)bytes)!=ESP_OK) goto done;
    for(size_t offset=0;offset<bytes;) {
        if(cancelled(opt)) { err=ESP_ERR_INVALID_STATE; goto done; }
        size_t left=bytes-offset;
        int n=esp_http_client_write(c,((const char *)in)+offset,(int)(left>4096?4096:left));
        if(n<=0) goto done;
        offset+=n;
    }
    phase="RELAY";
    /* Do not repeat a POST on timeout. Read the same response in bounded
     * intervals so the owner can cancel during the provider wait. */
    if(opt && esp_http_client_set_timeout_ms(c,500)!=ESP_OK) goto done;
    int64_t deadline=esp_timer_get_time()+30000000LL;
    int64_t len;
    do {
        if(cancelled(opt)) { err=ESP_ERR_INVALID_STATE; goto done; }
        len=esp_http_client_fetch_headers(c);
    } while(opt && len==-ESP_ERR_HTTP_EAGAIN && esp_timer_get_time()<deadline);
    if(len<0) {
        if(len==-ESP_ERR_HTTP_EAGAIN) err=ESP_ERR_TIMEOUT;
        goto done;
    }
    http_status=esp_http_client_get_status_code(c);
    switch(http_status) {
        case 200: break;
        case 401: err=ESP_ERR_INVALID_STATE; goto done;
        case 403: case 404: case 415: err=ESP_ERR_NOT_SUPPORTED; goto done;
        case 408: case 504: err=ESP_ERR_TIMEOUT; goto done;
        default: goto done;
    }
    if(!len || (opt && route!=APPROVE && !headers.v2)) goto done;
    if(route==DICTATE || route==APPROVE) {
        if(!headers.text || len>VOICE_DICTATION_BYTES || len>=(int64_t)*max) goto done;
    } else if(!headers.pcm || len%2 || len>640000 || (size_t)len/2>*max) goto done;
    int64_t read_by=esp_timer_get_time()+30000000LL;
    int got=0;
    while(got<len) {
        int base=got;
        int limit=(len-got>6400)?got+6400:(int)len;
        while(got<limit) {
            if(cancelled(opt)) { err=ESP_ERR_INVALID_STATE; goto done; }
            if(opt && esp_timer_get_time()>=read_by) { err=ESP_ERR_TIMEOUT; goto done; }
            int n=esp_http_client_read(c,(char *)out+got,limit-got);
            if(n==-ESP_ERR_HTTP_EAGAIN) {
                if(opt) continue;
                err=ESP_ERR_TIMEOUT;
                goto done;
            }
            if(n<=0) goto done;
            got+=n;
        }
        if(!base) first_ms=(uint32_t)((esp_timer_get_time()-started)/1000);
        if(streaming) {
            if(cancelled(opt)) { err=ESP_ERR_INVALID_STATE; goto done; }
            phase="PLAY";
            esp_err_t played=opt->play((const int16_t *)out+base/2,(size_t)(got-base)/2,!base,got==len);
            if(played!=ESP_OK) { err=played; goto done; }
        }
    }
    if(route==DICTATE || route==APPROVE) {
        char *draft=out;
        for(int i=0;i<len;i++) if(draft[i]<' ' || draft[i]>'~') goto done;
        draft[len]='\0';
    } else *max=(size_t)len/2;
    if(route==APPROVE && !visible_text((const char *)out)) goto done;
    if(route==TURN && opt && opt->assistant && opt->action && valid_action(&headers,opt))
        *opt->action=headers.action;
    if(day && headers.day.valid) *day=headers.day;
    if(gesture) *gesture=headers.gesture;
    if(route==TURN && opt) goodbye=headers.goodbye;
    phase="DONE";
    err=ESP_OK;
done:
    esp_http_client_close(c);
    esp_http_client_cleanup(c);
    return err;
}
static esp_err_t request(enum route route,const void *in,size_t n,void *out,
                         size_t *max,voice_day_t *day,enum pelusa_gesture *gesture,
                         const voice_options_t *opt) {
    if(gesture) *gesture=PELUSA_GESTURES;
    if(day) *day=(voice_day_t){.first="----"};
    int64_t started=esp_timer_get_time();
    first_ms=0;
    http_status=0;
    goodbye=false;
    phase="IDLE";
    if(route!=TURN || !opt || !opt->followup || opt->personal) voice_forget();
    const char *base=CONFIG_CODOL_RELAY_URL;
    const char *tail=strrchr(base,'/');
    char url[256];
    const char *path=route==APPROVE?"/v3/device":route==DICTATE?"/dictate":"/summary";
    if(!out||!max||!*max || strncmp(base,"https://",8) ||
       (route!=DIGEST && route!=APPROVE && (!in || n<4000 || n>128000)) ||
       (opt && !options_valid(opt)) ||
       strlen(CONFIG_CODOL_RELAY_TOKEN)<32 || strpbrk(CONFIG_CODOL_RELAY_TOKEN,"\r\n"))
        return ESP_ERR_INVALID_ARG;
    if(route!=TURN) {
        if(!tail || (size_t)(tail-base)<=8 || strcmp(tail,"/voice") || strpbrk(base,"?#@\r\n") ||
           (size_t)(tail-base)+strlen(path)>=sizeof url) return ESP_ERR_INVALID_ARG;
        memcpy(url,base,(size_t)(tail-base));
        strcpy(url+(tail-base),path);
        base=url;
    }
    if(cancelled(opt)) return ESP_ERR_INVALID_STATE;
    phase="WIFI";
    esp_err_t err=init_network();
    if(err!=ESP_OK) return err;
    xEventGroupClearBits(network,1);
    if((err=esp_wifi_start())!=ESP_OK) return err;
    err=esp_wifi_connect();
    if(err==ESP_OK) {
        err=ESP_ERR_TIMEOUT;
        for(int i=0;i<120;i++) {
            if(cancelled(opt)) { err=ESP_ERR_INVALID_STATE; break; }
            if(xEventGroupWaitBits(network,1,pdTRUE,pdFALSE,pdMS_TO_TICKS(100))&1) {
                err=ESP_OK;
                break;
            }
        }
    }
    /* A short USB conversation reuses a recent successful SNTP sync,
     * never an untrusted or unset clock carried over from power-on. */
    static int64_t synced_at;
    if(err==ESP_OK && (!opt || !synced_at || started-synced_at>=1800000000LL)) {
        phase="CLOCK";
        esp_sntp_config_t cfg=ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
        err=esp_netif_sntp_init(&cfg);
        if(err==ESP_OK) {
            for(int i=0;i<45;i++) {
                if(cancelled(opt)) { err=ESP_ERR_INVALID_STATE; break; }
                err=esp_netif_sntp_sync_wait(pdMS_TO_TICKS(200));
                if(err!=ESP_ERR_TIMEOUT) break;
            }
            if(err==ESP_OK) synced_at=esp_timer_get_time();
            esp_netif_sntp_deinit();
        }
    }
    if(err==ESP_OK && cancelled(opt)) err=ESP_ERR_INVALID_STATE;
    if(err==ESP_OK) err=post_audio(base,route,in,n,out,max,day,gesture,opt,started);
    esp_wifi_stop();
    return err;
}
esp_err_t voice_query_gesture(const int16_t *in,size_t n,int16_t *out,size_t *max,enum pelusa_gesture *gesture) {
    return request(TURN,in,n,out,max,NULL,gesture,NULL);
}
esp_err_t voice_summary(int16_t *out,size_t *max,voice_day_t *day) {
    return request(DIGEST,NULL,0,out,max,day,NULL,NULL);
}
esp_err_t voice_turn(const int16_t *in,size_t n,int16_t *out,size_t *max,
                     enum pelusa_gesture *hint,const voice_options_t *opt) {
    if(!opt) return ESP_ERR_INVALID_ARG;
    if(opt->action) *opt->action=(voice_action_t){0};
    esp_err_t err=request(TURN,in,n,out,max,NULL,hint,opt);
    /* A near-end interruption during USB playback may start a fresh turn
     * in this same conversation. Explicit cancellation still calls voice_forget. */
    bool cut=opt->followup && err==ESP_ERR_INVALID_STATE && !strcmp(phase,"PLAY");
    if((err!=ESP_OK && !cut) || goodbye) memset(context_id,0,sizeof context_id);
    return err;
}
esp_err_t voice_digest(int16_t *out,size_t *max,voice_day_t *day,const voice_options_t *opt) {
    if(!opt || !opt->personal) {
        voice_forget();
        if(day) *day=(voice_day_t){.first="----"};
        return ESP_ERR_NOT_SUPPORTED;
    }
    return request(DIGEST,NULL,0,out,max,day,NULL,opt);
}
esp_err_t voice_dictate(const int16_t *in,size_t n,char *out,size_t cap,const voice_options_t *opt) {
    if(!out || !cap || !opt) return ESP_ERR_INVALID_ARG;
    memset(out,0,cap);
    esp_err_t err=request(DICTATE,in,n,out,&cap,NULL,NULL,opt);
    if(err!=ESP_OK) memset(out,0,cap);
    return err;
}
esp_err_t voice_approve(const char *id,char out[109],const voice_options_t *opt) {
    if(!out || !opt || !opt->assistant || !action_id(id)) return ESP_ERR_INVALID_ARG;
    char json[64];
    int n=snprintf(json,sizeof json,"{\"id\":\"%s\",\"accept\":true}",id);
    size_t cap=109;
    out[0]=0;
    esp_err_t err=request(APPROVE,json,(size_t)n,out,&cap,NULL,NULL,opt);
    if(err!=ESP_OK) out[0]=0;
    return err;
}
#else
esp_err_t voice_approve(const char *id,char out[109],const voice_options_t *opt) {
    (void)id; (void)opt; if(out) out[0]=0;
    return ESP_ERR_NOT_SUPPORTED;
}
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
esp_err_t voice_turn(const int16_t *in,size_t n,int16_t *out,size_t *max,
                     enum pelusa_gesture *hint,const voice_options_t *opt) {
    (void)opt;
    return voice_query_gesture(in,n,out,max,hint);
}
esp_err_t voice_digest(int16_t *out,size_t *max,voice_day_t *day,const voice_options_t *opt) {
    (void)opt;
    return voice_summary(out,max,day);
}
esp_err_t voice_dictate(const int16_t *in,size_t n,char *out,size_t cap,const voice_options_t *opt) {
    (void)in;(void)n;(void)opt;
    if(out && cap) *out=0;
    return ESP_ERR_NOT_SUPPORTED;
}
#endif
