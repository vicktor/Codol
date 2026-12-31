#include "settings175.h"
#include <stddef.h>
#include <string.h>
#include <strings.h>
#ifdef ESP_PLATFORM
#include "esp_partition.h"
#include "nvs.h"
#include "wire02.h"
#include "esp_rom_crc.h"
#else
#include <zlib.h>
#define esp_rom_crc32_le crc32
#endif

_Static_assert(sizeof(settings175_t)==430,"Incorrect provisioning format");
settings175_t settings175;
char auth175[136];

bool settings175_network(const settings175_t *s) {
    if(!s || memcmp(s->magic,"CODOL175",8)) return false;
    uint32_t crc=0;
    for(int i=0;i<4;i++) crc|=(uint32_t)s->crc[i]<<(8*i);
    if(esp_rom_crc32_le(0,(const uint8_t *)s,offsetof(settings175_t,crc))!=crc) return false;
    return !s->ssid[32] && s->ssid[0] && !s->password[63] && strlen(s->password)>=8;
}
bool settings175_valid(const settings175_t *s) {
    if(!settings175_network(s) || s->url[191] || s->token[128] || strlen(s->token)<32 ||
       !strncasecmp(s->token,"sk-",3) || !strncasecmp(s->token,"AIza",4) ||
       !strncasecmp(s->token,"AQ.",3) || !strncasecmp(s->token,"emp_",4) ||
       !strncasecmp(s->token,"emps_",5))
        return false;
    if(strspn(s->token,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._~-")
       !=strlen(s->token)) return false;
    size_t n=strlen(s->url);
    if(n<15 || strncmp(s->url,"https://",8) || s->url[8]=='/' ||
       strcmp(s->url+n-6,"/voice") || strpbrk(s->url,"@?#\\")) return false;
    for(size_t i=0;i<n;++i) if(s->url[i]<33 || s->url[i]>126) return false;
    return true;
}

#ifdef ESP_PLATFORM
/* Bind the optional BLE override to this installation. A new USB config
 * replaces it, even when reinstalling the same SSID or selecting echo.
 * The layout and CRC of the first 430 bytes remain backwards compatible. */
typedef struct { uint8_t generation[16], wifi[108]; } override175_t;
static uint8_t generation[16];
static bool generation_ok;
esp_err_t settings175_override(nvs_handle_t nv,const uint8_t *wifi) {
    if(!generation_ok || !wifi || !wire02_wifi(wifi)) return ESP_ERR_INVALID_STATE;
    override175_t net;
    memcpy(net.generation,generation,sizeof generation);
    memcpy(net.wifi,wifi,sizeof net.wifi);
    esp_err_t e=nvs_set_blob(nv,"wifi_v2",&net,sizeof net);
    memset(&net,0,sizeof net);
    return e;
}
bool settings175_load(void) {
    const esp_partition_t *part=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,0x40,"settings");
    generation_ok=part && esp_partition_read(part,sizeof settings175,generation,sizeof generation)==ESP_OK;
    bool base=part && esp_partition_read(part,0,&settings175,sizeof settings175)==ESP_OK &&
              settings175_network(&settings175);
    if(!base) memset(&settings175,0,sizeof settings175);
    bool voice=base && settings175_valid(&settings175);
    /* An explicit Wi-Fi override never supplies or re-enables relay credentials. */
    nvs_handle_t nv;
    if(nvs_open("codol175",NVS_READWRITE,&nv)==ESP_OK) {
        override175_t net={0};
        size_t size=sizeof net;
        uint8_t *w=net.wifi;
        esp_err_t e=nvs_get_blob(nv,"wifi_v2",&net,&size);
        if(e==ESP_OK && generation_ok && size==sizeof net &&
           !memcmp(net.generation,generation,sizeof generation) && wire02_wifi(w)) {
            memcpy(settings175.magic,"CODOL175",8);
            memcpy(settings175.ssid,w,33);
            memcpy(settings175.password,w+33,64);
            uint32_t crc=esp_rom_crc32_le(0,(const uint8_t *)&settings175,offsetof(settings175_t,crc));
            memcpy(settings175.crc,&crc,4);
        } else if(e==ESP_OK && generation_ok && nvs_erase_key(nv,"wifi_v2")==ESP_OK) {
            (void)nvs_commit(nv);
        }
        memset(&net,0,sizeof net);
        nvs_close(nv);
    }
    if(!voice || !settings175_valid(&settings175)) {
        /* Echo mode can provision Wi-Fi without enabling any relay. */
        memset(settings175.url,0,sizeof settings175.url);
        memset(settings175.token,0,sizeof settings175.token);
        return false;
    }
    memcpy(auth175,"Bearer ",7);
    memcpy(auth175+7,settings175.token,sizeof settings175.token);
    return true;
}
#endif
