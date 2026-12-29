/* Còdol BOX, Rev 2.0. UI keeps running during HTTPS requests and playback. */
#include <stdatomic.h>
#include <string.h>
#include "sdkconfig.h"
#include "driver/gpio.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "audio.h"
#include "box.h"
#include "frame_stats.h"
#include "kws.h"
#include "vad.h"
#include "voice.h"
#include "caption.h"

enum { ASK=8*16000, REPLY=20*16000, KEY=0 };
static const char *TAG="codol";
static nvs_handle_t nv;
static vad_t vad;
static uint8_t blob[CODOL_KWS_MAX_BLOB];
static int16_t block[FRAME], *utterance;
#if CONFIG_CODOL_VOICE
static int16_t *answer;
#endif
static uint32_t now(void) { return (uint32_t)(esp_timer_get_time()/1000); }
typedef struct { enum codol_mood mood; int takes; unsigned energy; bool active; } view_t;
static QueueHandle_t views;
static enum codol_mood mood;
static uint32_t since;
static void publish(void) {
    view_t v={mood,codol_kws_count(),vad.energy,vad.active && !vad.quiet};
    xQueueOverwrite(views,&v);
}
static void animate(void *unused) {
    (void)unused;
    uint16_t *pixels=heap_caps_malloc(480*480*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    ESP_ERROR_CHECK(pixels?ESP_OK:ESP_ERR_NO_MEM);
    frame_stats_t stats={0};
    view_t v;
    for(;;) {
        xQueuePeek(views,&v,portMAX_DELAY);
        unsigned level=v.mood==SPEAKING ? box_volume() : v.energy;
        int64_t begin=esp_timer_get_time();
        unsigned mouth=v.mood==SPEAKING?codol_audio_mouth():0;
        enum face_damage damage=frame_render_with_mouth(&stats,pixels,v.mood,begin,level,v.takes,mouth);
#if CONFIG_CODOL_VOICE
        caption(pixels,v.mood,true);
#else
        caption(pixels,v.mood,false);
#endif
        int64_t drawn=esp_timer_get_time();
        ESP_ERROR_CHECK(box_draw(pixels,v.mood==REST,damage));
        frame_sample(&stats,begin,drawn,esp_timer_get_time());
        frame_schedule(&stats,v.mood==SPEAKING?level>1:v.active);
        TickType_t ticks=pdMS_TO_TICKS(frame_wait_ms(&stats,esp_timer_get_time()));
        vTaskDelay(ticks?ticks:1);
    }
}
static void change(enum codol_mood next) {
    vad_reset(&vad);
    mood=next;
    since=now();
    publish();
    ESP_LOGI(TAG,"estado=%d ejemplos=%d",(int)next,codol_kws_count());
}
static void prompt(enum codol_mood next) {
    change(next);
    if(codol_audio_beep()!=ESP_OK) change(FAILURE);
    since=now();
}
static void process(size_t n) {
    if(mood==LEARNING) {
        if(!codol_kws_train(utterance,n)) { change(FAILURE); return; }
        size_t bytes=codol_kws_export(blob,sizeof blob);
        bool ok=bytes && nvs_set_blob(nv,"wake",blob,bytes)==ESP_OK && nvs_commit(nv)==ESP_OK;
        memset(blob,0,sizeof blob);
        if(!ok) { codol_kws_clear(); change(FAILURE); }
        else if(codol_kws_count()<CODOL_KWS_MAX_TAKES) prompt(LEARNING);
        else change(READY);
    } else if(mood==LISTENING && n>=4000) {
        esp_err_t result=ESP_OK;
#if CONFIG_CODOL_VOICE
        change(THINKING);
        size_t count=REPLY;
        result=voice_query(utterance,n,answer,&count);
        if(result==ESP_OK) {
            change(SPEAKING);
            result=codol_audio_play(answer,count);
        }
        memset(answer,0,REPLY*sizeof *answer);
#else
        change(SPEAKING);
        result=codol_audio_play(utterance,n);
#endif
        if(result!=ESP_OK) ESP_LOGE(TAG,"Respuesta fallida %s",esp_err_to_name(result));
        change(result==ESP_OK?READY:FAILURE);
    } else if((mood==REST||mood==READY) && codol_kws_count()==CODOL_KWS_MAX_TAKES) {
        float score=0;
        bool hit=codol_kws_match(utterance,n,&score);
        ESP_LOGI(TAG,"similitud %.3f",(double)score);
        if(hit) prompt(LISTENING);
    }
}
static void control(unsigned duration) {
    memset(utterance,0,ASK*sizeof *utterance);
    if(duration>=6500) {
        esp_err_t err=nvs_erase_key(nv,"wake");
        if(err!=ESP_OK && err!=ESP_ERR_NVS_NOT_FOUND) { change(FAILURE); return; }
        if(nvs_commit(nv)!=ESP_OK) { change(FAILURE); return; }
        codol_kws_clear();
        change(READY);
    } else if(duration>=1800) {
        if(codol_kws_count()<CODOL_KWS_MAX_TAKES) prompt(LEARNING);
        else change(FAILURE);
    } else if(mood==LEARNING||mood==LISTENING) change(READY);
    else prompt(LISTENING);
}
static void run(void) {
    uint32_t down=0;
    bool held=false;
    for(;;) {
        esp_err_t err=codol_audio_read(block,FRAME);
        if(err==ESP_ERR_INVALID_RESPONSE) {
            vad_reset(&vad);
            if(mood==LISTENING||mood==LEARNING) change(FAILURE);
            memset(utterance,0,ASK*sizeof *utterance);
            continue;
        }
        ESP_ERROR_CHECK(err);
        bool touch=false;
        if(box_touch(&touch)!=ESP_OK) { change(FAILURE); continue; }
        bool active=touch||!gpio_get_level(KEY);
        uint32_t t=now();
        if(active&&!held) down=t;
        if(!active&&held) {
            held=false;
            if(t-down>=35) control(t-down);
            continue;
        }
        held=active;
        if(held) { vad_reset(&vad); continue; }
        uint32_t age=t-since;
        if((mood==FAILURE&&age>2600)||(mood==READY&&age>30000)||
           ((mood==LEARNING||mood==LISTENING)&&!vad.active&&age>12000)) {
            memset(utterance,0,ASK*sizeof *utterance);
            change(mood==READY?REST:READY);
        }
        if(mood==FAILURE) continue;
        if((mood==REST||mood==READY)&&codol_kws_count()!=CODOL_KWS_MAX_TAKES) continue;
        size_t cap=mood==LISTENING?ASK:CODOL_KWS_MAX_SAMPLES;
        size_t n=(mood==LISTENING?vad_feed:vad_feed_wake)(&vad,block,utterance,cap);
        if(n) {
            process(n);
            memset(utterance,0,cap*sizeof *utterance);
        }
        publish();
    }
}
void app_main(void) {
    ESP_ERROR_CHECK(box_init());
    gpio_config_t key={.mode=GPIO_MODE_INPUT,.pin_bit_mask=1ULL<<KEY,.pull_up_en=GPIO_PULLUP_ENABLE};
    ESP_ERROR_CHECK(gpio_config(&key));
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(nvs_open("codol_box",NVS_READWRITE,&nv));
    size_t bytes=sizeof blob;
    if(nvs_get_blob(nv,"wake",blob,&bytes)==ESP_OK && !codol_kws_import(blob,bytes))
        ESP_LOGW(TAG,"Plantilla inválida");
    memset(blob,0,sizeof blob);
    utterance=heap_caps_calloc(ASK,sizeof *utterance,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    ESP_ERROR_CHECK(utterance?ESP_OK:ESP_ERR_NO_MEM);
#if CONFIG_CODOL_VOICE
    answer=heap_caps_calloc(REPLY,sizeof *answer,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    ESP_ERROR_CHECK(answer?ESP_OK:ESP_ERR_NO_MEM);
#endif
    views=xQueueCreate(1,sizeof(view_t));
    ESP_ERROR_CHECK(views?ESP_OK:ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(xTaskCreatePinnedToCore(animate,"face",6144,NULL,3,NULL,1)==pdPASS?ESP_OK:ESP_ERR_NO_MEM);
    esp_err_t audio=codol_audio_init();
    if(audio!=ESP_OK) {
        ESP_LOGE(TAG,"Audio V2 %s",esp_err_to_name(audio));
        change(FAILURE);
        return;
    }
    change(READY);
    run();
}
