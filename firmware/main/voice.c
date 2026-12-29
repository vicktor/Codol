#include "sdkconfig.h"
#include "voice.h"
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
#include <string.h>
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
static esp_err_t http_event(esp_http_client_event_t *e) {
    if(e->event_id==HTTP_EVENT_ON_HEADER && e->header_key && e->header_value &&
       !strcasecmp(e->header_key,"Content-Type"))
        *(bool *)e->user_data=!strcasecmp(e->header_value,"application/octet-stream");
    return ESP_OK;
}
static esp_err_t post_audio(const int16_t *in,size_t samples,int16_t *out,size_t *max) {
    bool pcm=false;
    esp_http_client_config_t cfg={.event_handler=http_event,.user_data=&pcm,
        .url=CONFIG_CODOL_RELAY_URL,.method=HTTP_METHOD_POST,.timeout_ms=30000,
        .crt_bundle_attach=esp_crt_bundle_attach,.disable_auto_redirect=true
    };
    esp_http_client_handle_t c=esp_http_client_init(&cfg);
    if(!c) return ESP_ERR_NO_MEM;
    esp_err_t err=ESP_FAIL;
    if(esp_http_client_set_header(c,"Authorization",VOICE_AUTH)!=ESP_OK ||
       esp_http_client_set_header(c,"Content-Type","application/octet-stream")!=ESP_OK ||
       esp_http_client_open(c,(int)samples*2)!=ESP_OK) goto done;
    for(size_t offset=0;offset<samples*2;) {
        int n=esp_http_client_write(c,((const char *)in)+offset,(int)(samples*2-offset));
        if(n<=0) goto done;
        offset+=n;
    }
    int64_t len=esp_http_client_fetch_headers(c);
    if(len<=0 || len%2 || len>(int64_t)*max*2 || esp_http_client_get_status_code(c)!=200) goto done;
    if(!pcm) goto done;
    for(int got=0;got<len;) {
        int n=esp_http_client_read(c,(char *)out+got,(int)len-got);
        if(n<=0) goto done;
        got+=n;
    }
    *max=(size_t)len/2;
    err=ESP_OK;
done:
    esp_http_client_close(c);
    esp_http_client_cleanup(c);
    return err;
}
esp_err_t voice_query(const int16_t *in,size_t n,int16_t *out,size_t *max) {
    if(!in||!out||!max||n<4000||n>128000 || strncmp(CONFIG_CODOL_RELAY_URL,"https://",8) ||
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
    if(err==ESP_OK) err=post_audio(in,n,out,max);
    esp_wifi_stop();
    return err;
}
#else
esp_err_t voice_query(const int16_t *in,size_t n,int16_t *out,size_t *max) {
    (void)in;(void)n;(void)out;(void)max;
    return ESP_ERR_NOT_SUPPORTED;
}
#endif
