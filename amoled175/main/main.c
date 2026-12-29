/* Còdol, Waveshare ESP32-S3-Touch-AMOLED-1.75C. No BOX pin mappings. */
#include <string.h>
#include "driver/gpio.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "audio175.h"
#include "controls175.h"
#include "frame_stats.h"
#include "gallery175.h"
#include "kws.h"
#include "letters.h"
#include "modes175.h"
#include "panel175.h"
#include "power175.h"
#include "settings175.h"
#include "vad.h"
#include "voice.h"
#include "wake175.h"

enum { ASK=8*16000, REPLY=20*16000, KEY=0 };
static const char *TAG="codol175";
static nvs_handle_t nv;
static vad_t vad;
static uint8_t blob[CODOL_KWS_MAX_BLOB];
static int16_t block[FRAME], *utterance, *answer;
static bool online,training;
static uint32_t now(void) { return (uint32_t)(esp_timer_get_time()/1000); }
typedef struct { enum codol_mood mood; int takes; unsigned energy; bool active; unsigned pose; uint32_t pose_since; } view_t;
static QueueHandle_t views;
static TaskHandle_t owner;
static enum codol_mood mood;
static uint32_t since,pose_since;
static unsigned pose;

static void publish(void) {
    view_t v={mood,codol_kws_count(),vad.energy,vad.active && !vad.quiet,pose,pose_since};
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
        if(v.mood==REST) break;
        unsigned level=v.mood==SPEAKING ? audio175_volume() : v.energy;
        int64_t begin=esp_timer_get_time();
        unsigned mouth=v.mood==SPEAKING?codol_audio_mouth():0;
        enum face_damage damage=FACE_FULL;
        if(v.mood==READY && v.pose) {
            gallery175_draw(pixels,v.pose,now()-v.pose_since);
            stats=(frame_stats_t){.mood=READY,.started=begin,.origin=begin};
        } else if(v.mood==READY && frame_continues(&stats,READY,begin) &&
                  stats.origin && begin-stats.origin>=10000000) {
            /* Avoid permanent lettering on the AMOLED during long USB sessions. */
            stats.started=begin;
            face_draw_gesture(pixels,PELUSA_RESPIRAR,(uint32_t)((begin-stats.origin)/1000));
        } else {
            damage=frame_render_with_mouth(&stats,pixels,v.mood,begin,level,v.takes,mouth);
            const char *labels[MOODS]={"",v.takes==3?"TU FRASE":"HOLA CODOL",
                online?"ESCUCHO  IA":"ESCUCHO  ECO","CONSULTA IA",online?"VOZ IA":"ECO LOCAL","TU FRASE","OTRA VEZ"};
            letters(pixels,labels[v.mood],407,3,18,0xcefc);
        }
        int64_t drawn=esp_timer_get_time();
        ESP_ERROR_CHECK(panel175_draw(pixels,damage));
        frame_sample(&stats,begin,drawn,esp_timer_get_time());
        frame_schedule(&stats,v.mood==SPEAKING?level>1:v.active);
        TickType_t ticks=pdMS_TO_TICKS(frame_wait_ms(&stats,esp_timer_get_time()));
        vTaskDelay(ticks?ticks:1);
    }
    heap_caps_free(pixels);
    xTaskNotifyGive(owner);
    vTaskDelete(NULL);
}

static bool usb_present(void) {
    bool usb=false;
    for(int i=0;i<3;i++) {
        if(power175_usb(&usb)==ESP_OK) return usb;
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    ESP_LOGW(TAG,"Sin lectura de VBUS, suspendo la escucha de fondo");
    return false;
}
static void sleep_or_restart(void) {
    esp_err_t err=power175_sleep();
    /* A tap or USB plug-in may race the final transition. */
    if(err!=ESP_OK) {
        ESP_LOGE(TAG,"Reposo %s",esp_err_to_name(err));
        vTaskDelay(pdMS_TO_TICKS(500));
    }
    esp_restart();
}
static void standby(void) {
    if(views) {
        view_t stop={.mood=REST};
        xQueueOverwrite(views,&stop);
        ESP_ERROR_CHECK(ulTaskNotifyTake(pdTRUE,pdMS_TO_TICKS(1500))?ESP_OK:ESP_ERR_TIMEOUT);
        ESP_ERROR_CHECK_WITHOUT_ABORT(audio175_sleep());
    }
    ESP_ERROR_CHECK(panel175_sleep());
    /* Never wake a second time on the same finger. */
    unsigned failures=0;
    for(;;) {
        bool finger=false;
        if(panel175_touch(&finger)==ESP_OK) failures=0;
        else failures++;
        if(!finger && !failures && gpio_get_level(PANEL175_INT)) break;
        if(failures>=8) esp_restart();
        if(usb_present()) esp_restart();
        vTaskDelay(pdMS_TO_TICKS(60));
    }
    sleep_or_restart();
}
static void change(enum codol_mood next) {
    vad_reset(&vad);
    pose=0;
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
static void load_profile(void) {
    codol_kws_clear();
    size_t bytes=sizeof blob;
    if(nvs_get_blob(nv,"wake",blob,&bytes)==ESP_OK &&
       (!codol_kws_import(blob,bytes) || codol_kws_count()!=CODOL_KWS_MAX_TAKES))
        codol_kws_clear();
    memset(blob,0,sizeof blob);
}
static void finish(void) {
    memset(utterance,0,ASK*sizeof *utterance);
    if(training) {
        training=false;
        load_profile();
    }
    change(READY);
}
static void learn(size_t n) {
    if(!codol_kws_train(utterance,n)) {
        ESP_LOGW(TAG,"Toma rechazada %d",(int)codol_kws_last_reason());
        change(FAILURE);
        return;
    }
    if(codol_kws_count()<CODOL_KWS_MAX_TAKES) { prompt(LEARNING); return; }
    size_t bytes=codol_kws_export(blob,sizeof blob);
    bool ok=bytes && nvs_set_blob(nv,"wake",blob,bytes)==ESP_OK && nvs_commit(nv)==ESP_OK;
    memset(blob,0,sizeof blob);
    training=false;
    if(!ok) load_profile();
    change(ok?READY:FAILURE);
}
static void respond(size_t n) {
    if(n<4000) return;
    esp_err_t result=ESP_OK;
    if(online) {
        change(THINKING);
        size_t count=REPLY;
        result=voice_query(utterance,n,answer,&count);
        if(result==ESP_OK) {
            change(SPEAKING);
            result=codol_audio_play(answer,count);
        }
        memset(answer,0,REPLY*sizeof *answer);
    } else {
        change(SPEAKING);
        result=codol_audio_play(utterance,n);
    }
    if(result!=ESP_OK) ESP_LOGE(TAG,"Respuesta %s",esp_err_to_name(result));
    change(result==ESP_OK?READY:FAILURE);
}
static void wake_word(size_t n) {
    float score=0;
    bool trained=codol_kws_count()==CODOL_KWS_MAX_TAKES;
    bool hit=trained?codol_kws_match(utterance,n,&score):
                     wake175_predict(utterance,n,&score)!=WAKE_OTHER;
    ESP_LOGI(TAG,"detector=%s valor=%.3f activado=%d",trained?"personal":"base",(double)score,hit);
    if(hit && usb_present()) prompt(LISTENING);
}

static void control(enum key175 key) {
    memset(utterance,0,ASK*sizeof *utterance);
    if(key==NEXT_POSE) {
        pose=pose%GALLERY175+1;
        pose_since=now();
        vad_reset(&vad);
        publish();
    } else if(key==CLEAR_PROFILE) {
        training=false;
        esp_err_t err=nvs_erase_key(nv,"wake");
        if((err!=ESP_OK && err!=ESP_ERR_NVS_NOT_FOUND) || nvs_commit(nv)!=ESP_OK) {
            load_profile();
            change(FAILURE);
            return;
        }
        codol_kws_clear();
        change(READY);
    } else if(key==ENROLL) {
        training=true;
        codol_kws_clear();
        prompt(LEARNING);
    } else if(training || mood==LISTENING) finish();
    else prompt(LISTENING);
}

static void run(bool usb,bool woke) {
    uint32_t checked=now();
    if(woke) prompt(LISTENING);
    else change(READY);
    controls175_t controls={.ignore=woke,.last_active=now()};
    for(;;) {
        uint32_t t=now();
        if(t-checked>=180) {
            usb=usb_present();
            checked=t;
        }
        enum action175 act=mode175_tick(mood,usb,vad.active,training,t-since);
        if(act==STANDBY) standby();
        if(act==END_TURN) { finish(); continue; }
        if(act==RETRY_TAKE) { prompt(LEARNING); continue; }
        esp_err_t err=codol_audio_read(block,FRAME);
        if(err==ESP_ERR_INVALID_RESPONSE) {
            vad_reset(&vad);
            if(mood==LISTENING||mood==LEARNING) change(FAILURE);
            memset(utterance,0,ASK*sizeof *utterance);
            continue;
        }
        ESP_ERROR_CHECK(err);
        bool touch=false;
        if(panel175_touch(&touch)!=ESP_OK) touch=false;
        if(pose && now()-pose_since>=6000) pose=0;
        bool boot=!gpio_get_level(KEY);
        if(controls.held && !touch && !boot) usb=usb_present();
        enum key175 key=controls175_feed(&controls,now(),touch,boot,usb,mood==READY);
        if(key==HOLDING) { vad_reset(&vad); continue; }
        if(key!=NO_KEY) { control(key); continue; }
        if(mood==FAILURE) continue;
        bool question=mood==LISTENING;
        if(!question && mood!=LEARNING && !mode175_wake_mic(mood,usb)) continue;
        size_t cap=question?ASK:CODOL_KWS_MAX_SAMPLES;
        size_t n=(question?vad_feed:vad_feed_wake)(&vad,block,utterance,cap);
        if(n) {
            if(mood==LEARNING) learn(n);
            else if(question) respond(n);
            else wake_word(n);
            memset(utterance,0,cap*sizeof *utterance);
            usb=usb_present();
            checked=now();
        }
        publish();
    }
}

void app_main(void) {
    ESP_ERROR_CHECK(power175_init());
    bool usb=usb_present();
    enum boot175 mode=boot175_mode(usb,esp_sleep_get_wakeup_cause()==ESP_SLEEP_WAKEUP_TIMER,
                                   power175_woke_touch());
    if(mode==PROBE_SLEEP) sleep_or_restart();
    ESP_ERROR_CHECK(panel175_touch_init(power175_bus()));
    ESP_ERROR_CHECK(panel175_init(power175_bus()));
    if(mode==COLD_SLEEP) standby();
    esp_log_level_set("*",ESP_LOG_INFO);
    gpio_config_t key={.mode=GPIO_MODE_INPUT,.pin_bit_mask=1ULL<<KEY,.pull_up_en=GPIO_PULLUP_ENABLE};
    ESP_ERROR_CHECK(gpio_config(&key));
    esp_err_t nv_err=nvs_flash_init();
    if(nv_err==ESP_ERR_NVS_NO_FREE_PAGES || nv_err==ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase()); /* Còdol NVS only */
        nv_err=nvs_flash_init();
    }
    ESP_ERROR_CHECK(nv_err);
    ESP_ERROR_CHECK(nvs_open("codol175",NVS_READWRITE,&nv));
    load_profile();
    online=settings175_load();
    ESP_LOGI(TAG,"Modo %s, %s",usb?"USB":"bateria",online?"IA":"eco");
    utterance=heap_caps_calloc(ASK,sizeof *utterance,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(online) answer=heap_caps_calloc(REPLY,sizeof *answer,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    ESP_ERROR_CHECK(utterance && (!online || answer)?ESP_OK:ESP_ERR_NO_MEM);
    owner=xTaskGetCurrentTaskHandle();
    views=xQueueCreate(1,sizeof(view_t));
    ESP_ERROR_CHECK(views?ESP_OK:ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(xTaskCreatePinnedToCore(animate,"pelusa",6144,NULL,3,NULL,1)==pdPASS?ESP_OK:ESP_ERR_NO_MEM);
    esp_err_t audio=codol_audio_init();
    if(audio!=ESP_OK) {
        ESP_LOGE(TAG,"Audio %s",esp_err_to_name(audio));
        change(FAILURE);
        vTaskDelay(pdMS_TO_TICKS(4000));
        if(!usb_present()) standby();
        esp_restart();
    }
    run(usb_present(),mode==ASK_NOW);
}
