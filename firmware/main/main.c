#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "sdkconfig.h"
#include "driver/gpio.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_pm.h"
#include "esp_timer.h"
#if CONFIG_CODOL_PANEL_EXPERIMENTAL
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#endif
#include "nvs_flash.h"
#include "nvs.h"
#include "audio.h"
#include "display.h"
#include "frame_stats.h"
#include "kws.h"
#include "vad.h"
#include "voice.h"

#define KEY GPIO_NUM_46
#define ASK_FRAMES (8*16000)
#define RESPONSE_FRAMES (20*16000)
static const char *TAG="codol";
static vad_t vad;
static uint8_t blob[CODOL_KWS_MAX_BLOB];
static int16_t block[FRAME],*utterance,*answer;
static uint16_t *pixels;
static nvs_handle_t nv;
static enum codol_mood mood=REST;
static uint32_t since,painted,interval_ms=100;
static bool on;
static uint32_t now(void) { return (uint32_t)(esp_timer_get_time()/1000); }
static bool save_voice(void) {
    size_t n=codol_kws_export(blob,sizeof blob);
    bool saved=n && nvs_set_blob(nv,"wake",blob,n)==ESP_OK && nvs_commit(nv)==ESP_OK;
    if(!saved) {
        codol_kws_clear();
        ESP_LOGE(TAG,"No se pudo guardar la plantilla de voz");
    }
    memset(blob,0,sizeof blob);
    return saved;
}
static esp_err_t draw_frame(enum codol_mood state,int takes,unsigned energy) {
    static frame_stats_t stats;
    int64_t start=esp_timer_get_time();
    frame_render(&stats,pixels,state,start,energy,takes);
    int64_t drawn=esp_timer_get_time();
    esp_err_t result=codol_display_draw(pixels);
    if(result==ESP_OK) frame_sample(&stats,start,drawn,esp_timer_get_time());
    return result;
}
static void paint(void) {
    if(!on) return;
    painted=now();
    ESP_ERROR_CHECK(draw_frame(mood,codol_kws_count(),vad.energy));
    /* Dejar tiempo al lector I²S si el cuadro tarda más de 30 ms. */
    interval_ms=frame_interval(mood,now()-painted);
}

#if CONFIG_CODOL_PANEL_EXPERIMENTAL
/* La tarea principal enciende y pinta el primer cuadro antes de ceder el
 * búfer. Conserva el control exclusivo de U8, táctil, I2S y red. La tarea
 * gráfica sólo usa draw_bitmap con el panel ya iluminado. No hay acceso
 * simultáneo al lienzo de face.c ni apagado durante una transferencia RGB.
 */
static TaskHandle_t animator;
static SemaphoreHandle_t frame_done;
static struct {
    enum codol_mood state;
    int takes;
    esp_err_t result;
} animation;

static void animate(void *unused) {
    (void)unused;
    for(;;) {
        /* Consumir las dos notificaciones por separado aun cuando una
         * consulta local termine antes de que se ejecute esta tarea. */
        ulTaskNotifyTake(pdFALSE,portMAX_DELAY);
        esp_err_t result=ESP_OK;
        while(!ulTaskNotifyTake(pdFALSE,pdMS_TO_TICKS(40)+1)) {
            if(result!=ESP_OK) continue;
            unsigned level=animation.state==SPEAKING ? codol_audio_output_level() : 0;
            result=draw_frame(animation.state,animation.takes,level);
        }
        /* Un error gráfico se atiende en la tarea principal después de
         * silenciar el amplificador y descartar el eco del micrófono. */
        animation.result=result;
        xSemaphoreGive(frame_done);
    }
}
static void animation_start(void) {
    animation.state=mood;
    animation.takes=codol_kws_count();
    xTaskNotifyGive(animator);
}
static void animation_stop(void) {
    xTaskNotifyGive(animator);
    xSemaphoreTake(frame_done,portMAX_DELAY);
    ESP_ERROR_CHECK(animation.result);
}
#else
static void animation_start(void) {}
static void animation_stop(void) {}
#endif

static void transition(enum codol_mood next) {
    vad_reset(&vad);
    mood=next;
#if CONFIG_CODOL_PANEL_EXPERIMENTAL
    if(next==REST) {
        if(on) {
            paint();
            ESP_ERROR_CHECK(codol_display_power(false));
            on=false;
        }
    } else {
        if(!on) ESP_ERROR_CHECK(codol_display_power(true));
        on=true;
        paint();
    }
#endif
    since=now();
    ESP_LOGI(TAG,"estado=%d ejemplos=%d",(int)next,codol_kws_count());
}
static void listen(void) {
    transition(LISTENING);
    ESP_ERROR_CHECK(codol_audio_beep());
    since=now();
}
static void controls(void) {
    static bool held,touch;
    static uint32_t down,last_touch;
    bool key=gpio_get_level(KEY)!=0;
    uint32_t t=now();
    if(key && !held) down=t;
    if(!key && held && t-down>=50) {
        uint32_t duration=t-down;
        if(duration>=6500) {
            esp_err_t e=nvs_erase_key(nv,"wake");
            if(e!=ESP_OK && e!=ESP_ERR_NVS_NOT_FOUND) ESP_ERROR_CHECK(e);
            ESP_ERROR_CHECK(nvs_commit(nv));
            codol_kws_clear();
            transition(READY);
        } else if(duration>=1800) {
            if(codol_kws_count()<CODOL_KWS_MAX_TAKES) {
                transition(LEARNING);
                ESP_ERROR_CHECK(codol_audio_beep());
                since=now();
            } else transition(FAILURE);
        } else if(mood==LISTENING || mood==LEARNING) transition(REST);
        else listen();
    }
    held=key;
    if(!on) touch=false;
    if(on && t-last_touch>=100) {
        uint16_t x=0,y=0;
        bool pressed=codol_touch(&x,&y);
        if(pressed&&!touch) {
            if(mood==READY) listen();
            else if(mood==LEARNING||mood==LISTENING) transition(REST);
        }
        touch=pressed;
        last_touch=t;
    }
}
static void handle_voice(size_t n) {
    if(mood==LEARNING) {
        if(codol_kws_train(utterance,n)) {
            if(!save_voice()) { transition(FAILURE); return; }
            if(codol_kws_count()<CODOL_KWS_MAX_TAKES) {
                transition(LEARNING);
                ESP_ERROR_CHECK(codol_audio_beep());
                since=now();
            } else transition(READY);
        } else transition(FAILURE);
    } else if(mood==LISTENING) {
        if(n<4000) return;
        transition(THINKING);
        size_t count=RESPONSE_FRAMES;
        animation_start();
        esp_err_t e=voice_query(utterance,n,answer,&count);
        animation_stop();
        if(e==ESP_OK || e==ESP_ERR_NOT_SUPPORTED) {
            transition(SPEAKING);
            animation_start();
            esp_err_t playback=e==ESP_OK ? codol_audio_play(answer,count) : codol_audio_beep();
            if(e==ESP_OK) memset(answer,0,count*sizeof(*answer));
            animation_stop();
            ESP_ERROR_CHECK(playback);
            transition(READY);
        } else {
            ESP_LOGW(TAG,"Respuesta no disponible (%s)",esp_err_to_name(e));
            memset(answer,0,RESPONSE_FRAMES*sizeof(*answer));
            transition(FAILURE);
        }
    } else if(codol_kws_count()==CODOL_KWS_MAX_TAKES) {
        float score=0.f;
        uint32_t started=now();
        if(codol_kws_match(utterance,n,&score)) {
            ESP_LOGI(TAG,"kws_ms=%lu similitud=%.3f",(unsigned long)(now()-started),(double)score);
            listen();
        }
    }
}
void app_main(void) {
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(nvs_open("codol",NVS_READWRITE,&nv));
    size_t bytes=sizeof blob;
    esp_err_t e=nvs_get_blob(nv,"wake",blob,&bytes);
    if(e!=ESP_ERR_NVS_NOT_FOUND && (e!=ESP_OK || !codol_kws_import(blob,bytes)))
        ESP_LOGW(TAG,"Plantilla local no válida. Mantén pulsado 7 s para borrar.");
    memset(blob,0,sizeof blob);
    utterance=heap_caps_calloc(ASK_FRAMES,sizeof(*utterance),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    ESP_ERROR_CHECK(utterance?ESP_OK:ESP_ERR_NO_MEM);
#if CONFIG_CODOL_VOICE
    answer=heap_caps_calloc(RESPONSE_FRAMES,sizeof(*answer),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    ESP_ERROR_CHECK(answer?ESP_OK:ESP_ERR_NO_MEM);
#endif
#if CONFIG_CODOL_PANEL_EXPERIMENTAL
    pixels=heap_caps_calloc(480*480,sizeof(*pixels),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    ESP_ERROR_CHECK(pixels?ESP_OK:ESP_ERR_NO_MEM);
    frame_done=xSemaphoreCreateBinary();
    ESP_ERROR_CHECK(frame_done?ESP_OK:ESP_ERR_NO_MEM);
    BaseType_t created=xTaskCreate(animate,"codol_lcd",6144,NULL,tskIDLE_PRIORITY+1,&animator);
    ESP_ERROR_CHECK(created==pdPASS?ESP_OK:ESP_ERR_NO_MEM);
#endif
#if CONFIG_PM_ENABLE
    esp_pm_config_t pm={.max_freq_mhz=160,.min_freq_mhz=80,.light_sleep_enable=false};
    ESP_ERROR_CHECK(esp_pm_configure(&pm));
#endif
    gpio_config_t key={.pin_bit_mask=1ULL<<KEY,.mode=GPIO_MODE_INPUT};
    ESP_ERROR_CHECK(gpio_config(&key));
    ESP_ERROR_CHECK(codol_display_init());
    ESP_ERROR_CHECK(codol_audio_init());
    transition(READY);
    for(;;) {
        controls();
        esp_err_t err=codol_audio_read(block,FRAME);
        if(err==ESP_ERR_INVALID_RESPONSE) {
            vad_reset(&vad);
            if(mood==LISTENING||mood==LEARNING) transition(FAILURE);
            ESP_LOGW(TAG,"Discontinuidad en captura");
            continue;
        }
        ESP_ERROR_CHECK(err);
        uint32_t elapsed=now()-since;
        if((mood==READY&&elapsed>=3500)||(mood==FAILURE&&elapsed>=2200)||
           ((mood==LISTENING||mood==LEARNING)&&elapsed>=12000)) {
            memset(utterance,0,ASK_FRAMES*sizeof(*utterance));
            transition(REST);
        }
        if(on && now()-painted>=interval_ms) paint();
        if(gpio_get_level(KEY)) { vad_reset(&vad); continue; }
        if(mood==REST||mood==READY||mood==LEARNING||mood==LISTENING) {
            size_t cap=mood==LISTENING?ASK_FRAMES:CODOL_KWS_MAX_SAMPLES;
            size_t n=(mood==LISTENING?vad_feed:vad_feed_wake)(&vad,block,utterance,cap);
            if(n) {
                handle_voice(n);
                memset(utterance,0,cap*sizeof(*utterance));
            }
        }
    }
}
