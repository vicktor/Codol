/* Ephemeral maintenance boot. The HTTP task owns auth, persistent settings
 * and OTA staging. Only the user at the device can select a staged slot. */
#include "portal175.h"
#include "portal_screen.h"
#include "gate175.h"
#include "ota175.h"
#include "settings175.h"
#include "power175.h"
#include "confirm175.h"
#include "panel175.h"
#include "report02.h"
#include <stdatomic.h>
#include "cJSON.h"
#include "esp_attr.h"
#include "esp_app_desc.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_http_server.h"
#include "esp_netif.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "mdns.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

extern const uint8_t html_start[] asm("_binary_index_html_start");
extern const uint8_t html_end[] asm("_binary_index_html_end");
extern const uint8_t png_start[] asm("_binary_pelusa_png_start");
extern const uint8_t png_end[] asm("_binary_pelusa_png_end");

#define REQUEST_MAGIC UINT32_C(0x175c5742)
#define TRY(call) do { esp_err_t e_=(call); if(e_!=ESP_OK) return e_; } while(0)
enum { WINDOW_SECONDS=600, MAX_IMAGE=6*1024*1024+64 };
static RTC_NOINIT_ATTR volatile uint32_t request;
static nvs_handle_t config_nvs;
static char address[16];
static gate175_t auth;
static prefs175_t current;
static httpd_handle_t http;
static int64_t deadline;
static atomic_bool leaving;
static bool mdns_ok,wifi_started;
static uint16_t *pixels;
typedef struct {
    enum panel_stage stage;
    char pin[7],version[32];
    unsigned percent,serial,brightness;
} display_t;
static display_t display;
static portMUX_TYPE guard=portMUX_INITIALIZER_UNLOCKED;

void portal175_request(void) {
    request=REQUEST_MAGIC;
    esp_restart();
}
bool portal175_requested(void) {
    bool wanted=esp_reset_reason()==ESP_RST_SW && request==REQUEST_MAGIC;
    request=0;
    report02_load(wanted);
    return wanted;
}
static bool powered(void) {
    bool usb=false;
    return power175_usb(&usb)==ESP_OK && usb;
}
static int seconds(void) {
    int64_t us=deadline-esp_timer_get_time();
    return us>0 ? (int)((us+999999)/1000000) : 0;
}
static bool available(void) { return !atomic_load(&leaving) && seconds()>0; }
static display_t snapshot(void) {
    portENTER_CRITICAL(&guard);
    display_t copy=display;
    portEXIT_CRITICAL(&guard);
    return copy;
}
static void show(enum panel_stage stage,unsigned percent) {
    display_t frame={.stage=stage,.percent=percent,.brightness=current.brightness};
    if(stage==WEB_PAIR) memcpy(frame.pin,auth.pin,sizeof frame.pin);
    if(stage==WEB_PENDING) snprintf(frame.version,sizeof frame.version,"%s",ota175_version());
    portENTER_CRITICAL(&guard);
    frame.serial=display.serial+1;
    display=frame;
    portEXIT_CRITICAL(&guard);
}
static void draw(display_t d) {
    if(!pixels) return;
    if(panel175_brightness(d.brightness)!=ESP_OK) { atomic_store(&leaving,true); return; }
    portal_screen(pixels,d.stage,d.pin,address,d.version,d.percent);
    if(panel175_draw(pixels,FACE_FULL)!=ESP_OK) atomic_store(&leaving,true);
}
static void renew(void) {
    memset(&auth,0,sizeof auth);
    /* RF is on at this point. Never send this PIN to a network client. */
    uint32_t r;
    do r=esp_random(); while(r>=UINT32_C(4294000000));
    snprintf(auth.pin,sizeof auth.pin,"%06u",(unsigned)(r%1000000));
    show(WEB_PAIR,0);
}
static esp_err_t respond(httpd_req_t *req,const char *body) {
    httpd_resp_set_type(req,"application/json; charset=utf-8");
    return httpd_resp_sendstr(req,body);
}
static esp_err_t reject(httpd_req_t *req,const char *status,const char *message) {
    char body[224];
    snprintf(body,sizeof body,"{\"error\":\"%s\"}",message);
    httpd_resp_set_status(req,status);
    httpd_resp_set_hdr(req,"Connection","close");
    (void)respond(req,body);
    /* Never interpret an unread POST body as the following request. */
    return ESP_FAIL;
}
static bool origin_ok(httpd_req_t *req) {
    char host[48],origin[80];
    if(httpd_req_get_hdr_value_str(req,"Host",host,sizeof host)!=ESP_OK) return false;
    bool present=httpd_req_get_hdr_value_len(req,"Origin")!=0;
    if(present && httpd_req_get_hdr_value_str(req,"Origin",origin,sizeof origin)!=ESP_OK)
        return false;
    return gate175_origin(host,present?origin:NULL,address);
}
static esp_err_t status(httpd_req_t *req) {
    display_t d=snapshot();
    char body[460];
    const char *phase=d.stage==WEB_UPLOAD?"upload":d.stage==WEB_PENDING?"pending":
                      d.stage==WEB_INSTALLING?"reboot":d.stage==WEB_INVALID?"error":"idle";
    snprintf(body,sizeof body,
        "{\"sim\":false,\"usb\":true,\"version\":\"%.31s\",\"brightness\":%u,\"volume\":%u,"
        "\"lift\":%s,\"canLift\":%s,\"gestures\":%s,\"stage\":\"%s\",\"next\":\"%s\","
        "\"seconds\":%d,\"locked\":%s}",
        esp_app_get_description()->version,(unsigned)current.brightness,(unsigned)current.volume,
        current.lift?"true":"false",CODOL_LIFT?"true":"false",current.gestures?"true":"false",
        phase,d.version,seconds(),auth.failures>=5?"true":"false");
    return respond(req,body);
}
static esp_err_t pair(httpd_req_t *req,const char *pin) {
    if(auth.paired) return reject(req,"409 Conflict","Ya hay una sesión. Cierra el panel en la placa y vuelve a abrirlo.");
    if(!gate175_pair(&auth,pin)) {
        if(auth.failures>=5) {
            show(WEB_LOCK,0);
            return reject(req,"429 Too Many Requests","PIN bloqueado. Vuelve a abrir el panel en la placa.");
        }
        return reject(req,"401 Unauthorized","El PIN no coincide.");
    }
    uint8_t bytes[16];
    esp_fill_random(bytes,sizeof bytes);
    for(unsigned i=0;i<sizeof bytes;i++)
        snprintf(auth.token+i*2,3,"%02x",(unsigned)bytes[i]);
    char body[64];
    snprintf(body,sizeof body,"{\"token\":\"%s\"}",auth.token);
    show(WEB_OPEN,0);
    return respond(req,body);
}
static bool mime(httpd_req_t *req,const char *type) {
    char header[64];
    return httpd_req_get_hdr_value_str(req,"Content-Type",header,sizeof header)==ESP_OK &&
           !strcasecmp(header,type);
}
static bool parse_settings(char *data,prefs175_t *p) {
    cJSON *root=cJSON_ParseWithOpts(data,NULL,true);
    if(!root) return false;
    cJSON *b=cJSON_GetObjectItemCaseSensitive(root,"brightness");
    cJSON *v=cJSON_GetObjectItemCaseSensitive(root,"volume");
    cJSON *l=cJSON_GetObjectItemCaseSensitive(root,"lift");
    cJSON *g=cJSON_GetObjectItemCaseSensitive(root,"gestures");
    bool valid=cJSON_IsObject(root) && cJSON_GetArraySize(root)==4 &&
        cJSON_IsNumber(b) && b->valuedouble==b->valueint && b->valueint>=5 && b->valueint<=100 &&
        cJSON_IsNumber(v) && v->valuedouble==v->valueint && v->valueint>=0 && v->valueint<=100 &&
        cJSON_IsBool(l) && cJSON_IsBool(g) && (CODOL_LIFT || !cJSON_IsTrue(l));
    if(valid) *p=(prefs175_t){b->valueint,v->valueint,cJSON_IsTrue(l),cJSON_IsTrue(g)};
    cJSON_Delete(root);
    return valid;
}
static esp_err_t save(httpd_req_t *req) {
    char data[256];
    if(!mime(req,"application/json") || !req->content_len || req->content_len>=sizeof data)
        return reject(req,"400 Bad Request","Formato de ajustes incorrecto.");
    size_t read=0;
    while(read<req->content_len && available()) {
        int n=httpd_req_recv(req,data+read,req->content_len-read);
        if(n<=0) return ESP_FAIL;
        read+=n;
    }
    if(!available()) return ESP_FAIL;
    data[read]=0;
    prefs175_t p;
    if(memchr(data,0,read) || !parse_settings(data,&p))
        return reject(req,"400 Bad Request","Comprueba los valores de los ajustes.");
    if(memcmp(&current,&p,sizeof p) && !prefs175_save(config_nvs,p))
        return reject(req,"500 Internal Server Error","No se pudieron guardar los ajustes.");
    current=p;
    show(WEB_OPEN,0);
    return respond(req,"{\"ok\":true}");
}
static esp_err_t upload(httpd_req_t *req) {
    if(!mime(req,"application/octet-stream"))
        return reject(req,"415 Unsupported Media Type","Se necesita un archivo .codol.");
    if(req->content_len<=64 || req->content_len>MAX_IMAGE)
        return reject(req,"413 Payload Too Large","Tamaño de firmware incorrecto.");
    /* Keep flash writes out of external RAM. One HTTP worker, no buffering
     * of whole images. A disconnect or a closed panel leaves boot unchanged. */
    static uint8_t block[4096];
    size_t pos=0;
    unsigned previous=0;
    show(WEB_UPLOAD,0);
    esp_err_t err=ota175_begin(req->content_len);
    while(err==ESP_OK && pos<req->content_len && available()) {
        size_t remaining=req->content_len-pos;
        int n=httpd_req_recv(req,(char *)block,remaining>sizeof block?sizeof block:remaining);
        if(n<=0 || !available()) { err=ESP_FAIL; break; }
        err=ota175_write(block,(size_t)n);
        pos+=n;
        unsigned percentage=(unsigned)(pos*100/req->content_len);
        if(percentage!=previous) {
            previous=percentage;
            show(WEB_UPLOAD,percentage);
        }
    }
    if(err==ESP_OK && available() && pos==req->content_len) err=ota175_finish();
    else if(err==ESP_OK) err=ESP_FAIL;
    if(err!=ESP_OK || !available()) {
        ota175_cancel();
        show(WEB_INVALID,0);
        return reject(req,"422 Unprocessable Entity",err==ESP_ERR_NOT_FOUND?
            "La clave del propietario no está instalada. Configura la placa por USB.":
            "Comprueba la firma, el modelo y la versión del firmware.");
    }
    show(WEB_PENDING,100);
    return respond(req,"{\"ok\":true}");
}
static esp_err_t handler(httpd_req_t *req) {
    httpd_resp_set_hdr(req,"Cache-Control","no-store");
    httpd_resp_set_hdr(req,"X-Content-Type-Options","nosniff");
    httpd_resp_set_hdr(req,"Referrer-Policy","same-origin");
    httpd_resp_set_hdr(req,"Content-Security-Policy",
        "default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; "
        "img-src 'self' data:; connect-src 'self'; frame-ancestors 'none'; base-uri 'none'; form-action 'none'");
    if(!available() || !origin_ok(req)) return reject(req,"403 Forbidden","Origen o sesión no válidos.");
    if(req->method==HTTP_GET) {
        if(!strcmp(req->uri,"/api/status")) return status(req);
        if(!strcmp(req->uri,"/pelusa.png")) {
            httpd_resp_set_type(req,"image/png");
            return httpd_resp_send(req,(const char *)png_start,png_end-png_start);
        }
        httpd_resp_set_type(req,"text/html; charset=utf-8");
        return httpd_resp_send(req,(const char *)html_start,html_end-html_start);
    }
    char key[40]={0};
    if(httpd_req_get_hdr_value_str(req,"X-Codol",key,sizeof key)!=ESP_OK)
        return reject(req,"401 Unauthorized","Introduce el PIN de la pantalla.");
    bool image=!strcmp(req->uri,"/api/update"),config=!strcmp(req->uri,"/api/settings");
    if(!image && !config && req->content_len) return reject(req,"400 Bad Request","Solicitud incorrecta.");
    if(!strcmp(req->uri,"/api/pair")) return pair(req,key);
    if(!gate175_authorized(&auth,key)) return reject(req,"401 Unauthorized","Vuelve a enlazar el panel.");
    if(!strcmp(req->uri,"/api/report")) {
        char body[1536];
        if(!report02_json(body,sizeof body))
            return reject(req,"500 Internal Server Error","No se pudo preparar el diagnóstico.");
        return respond(req,body);
    }
    if(image || config) {
        if(snapshot().stage==WEB_PENDING) return reject(req,"409 Conflict","Ya hay una versión pendiente.");
        return image?upload(req):save(req);
    }
    ota175_cancel();
    if(!strcmp(req->uri,"/api/logout")) renew();
    else show(WEB_OPEN,0);
    return respond(req,"{\"ok\":true}");
}

static esp_err_t start_server(void) {
    TRY(esp_netif_init());
    TRY(esp_event_loop_create_default());
    esp_netif_t *net=esp_netif_create_default_wifi_sta();
    if(!net) return ESP_FAIL;
    wifi_init_config_t init=WIFI_INIT_CONFIG_DEFAULT();
    TRY(esp_wifi_init(&init));
    TRY(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    TRY(esp_wifi_set_mode(WIFI_MODE_STA));
    wifi_config_t cfg={0};
    cfg.sta.threshold.authmode=WIFI_AUTH_WPA2_PSK;
    size_t n=strlen(settings175.ssid),m=strlen(settings175.password);
    if(!n || n>sizeof cfg.sta.ssid || m<8 || m>=sizeof cfg.sta.password)
        return ESP_ERR_INVALID_ARG;
    memcpy(cfg.sta.ssid,settings175.ssid,n);
    memcpy(cfg.sta.password,settings175.password,m);
    TRY(esp_wifi_set_config(WIFI_IF_STA,&cfg));
    memset(&cfg,0,sizeof cfg);
    TRY(esp_wifi_start());
    wifi_started=true;
    TRY(esp_wifi_connect());
    esp_netif_ip_info_t info={0};
    for(int i=0;i<150;i++) {
        if(!powered()) return ESP_ERR_INVALID_STATE;
        if(esp_netif_get_ip_info(net,&info)==ESP_OK && info.ip.addr) break;
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    if(!info.ip.addr) return ESP_ERR_TIMEOUT;
    snprintf(address,sizeof address,IPSTR,IP2STR(&info.ip));
    if(mdns_init()==ESP_OK) {
        mdns_ok=true;
        if(mdns_hostname_set("codol")==ESP_OK)
            (void)mdns_service_add("Codol 1.75C","_http","_tcp",80,NULL,0);
    }
    /* No access point, cloud requests, captive portal or background scan. */
    httpd_config_t config=HTTPD_DEFAULT_CONFIG();
    config.max_open_sockets=4;
    config.max_uri_handlers=9;
    config.stack_size=16384;
    config.recv_wait_timeout=3;
    config.send_wait_timeout=3;
    config.lru_purge_enable=true;
    deadline=esp_timer_get_time()+(int64_t)WINDOW_SECONDS*1000000;
    renew();
    TRY(httpd_start(&http,&config));
    static const char *paths[]={"/","/pelusa.png","/api/status","/api/pair",
        "/api/settings","/api/update","/api/cancel","/api/logout","/api/report"};
    for(unsigned i=0;i<sizeof paths/sizeof paths[0];i++) {
        httpd_uri_t route={.uri=paths[i],.method=i<3?HTTP_GET:HTTP_POST,.handler=handler};
        TRY(httpd_register_uri_handler(http,&route));
    }
    return ESP_OK;
}

static void shutdown_network(void) {
    atomic_store(&leaving,true);
    if(http) { httpd_stop(http); http=NULL; }
    if(mdns_ok) { mdns_free(); mdns_ok=false; }
    if(wifi_started) { (void)esp_wifi_stop(); wifi_started=false; }
    memset(&auth,0,sizeof auth);
}

/* No HTTP endpoint can call install. A new, debounced press and release of
 * BOOT after seeing the pending image is required. Never reset on a low
 * strapping pin. Serial prevents a cancelled/replaced upload being accepted. */
static unsigned wait_for_user(void) {
    display_t d={0};
    install_key175_t confirmation={0};
    while(available() && powered()) {
        bool touched=false;
        if(panel175_touch(&touched)!=ESP_OK || touched || power175_pwr_down()) break;
        display_t next=snapshot();
        if(next.serial!=d.serial) {
            draw(next);
            d=next;
            confirmation=(install_key175_t){.last_busy=(uint32_t)(esp_timer_get_time()/1000)};
        }
        bool boot=!gpio_get_level(GPIO_NUM_0);
        if(d.stage==WEB_PENDING &&
           install_key175_poll(&confirmation,(uint32_t)(esp_timer_get_time()/1000),boot))
            return d.serial;
        vTaskDelay(pdMS_TO_TICKS(d.stage==WEB_PENDING?10:40));
    }
    return 0;
}
static void notice(enum panel_stage stage) {
    show(stage,0);
    draw(snapshot());
    for(unsigned i=0;i<55 && powered();i++) {
        bool tap=false;
        if(panel175_touch(&tap)==ESP_OK && tap) break;
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}
void portal175_run(nvs_handle_t nv,prefs175_t prefs) {
    config_nvs=nv;
    current=prefs;
    pixels=heap_caps_malloc(480*480*sizeof *pixels,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!pixels || !powered()) return;
    if(!settings175.ssid[0]) { notice(WEB_NO_NETWORK); return; }
    show(WEB_CONNECTING,0);
    draw(snapshot());
    if(atomic_load(&leaving) || start_server()!=ESP_OK) {
        shutdown_network();
        if(powered()) notice(WEB_FAILURE);
        return;
    }
    unsigned approved=wait_for_user();
    /* Joining the HTTP worker before accessing the OTA handle is important
     * even if the browser aborted a large POST mid-sector. */
    shutdown_network();
    display_t d=snapshot();
    if(approved && d.serial==approved && d.stage==WEB_PENDING && seconds() && powered()) {
        d.stage=WEB_INSTALLING;
        draw(d);
        if(powered() && !power175_pwr_down() && gpio_get_level(GPIO_NUM_0) &&
           ota175_install()==ESP_OK)
            esp_restart();
        notice(WEB_INVALID);
    }
    ota175_cancel();
}
