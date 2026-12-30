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
#include "keypad175.h"
#include "card175.h"
#include "frame_stats.h"
#include "gallery175.h"
#include "gravity175.h"
#include "lift175.h"
#include "link175.h"
#include "esp_attr.h"
#include <time.h>
#include "kws.h"
#include "letters.h"
#include "modes175.h"
#include "ota175.h"
#include "panel175.h"
#include "portal175.h"
#include "power175.h"
#include "settings175.h"
#include "vad.h"
#include "voice.h"
#include "wake175.h"

enum { ASK=8*16000, REPLY=20*16000, REACTION_MS=1400 };
static const char *TAG="codol175";
static nvs_handle_t nv;
static prefs175_t prefs;
static vad_t vad;
static uint8_t blob[CODOL_KWS_MAX_BLOB];
static int16_t block[FRAME], *utterance, *answer;
static bool online,training,audio_on,preview,angry,manual_mute;
static confirmation175_t approval;
static card175_t card;
static phone175_t phone;
/* Deep sleep retains a bounded weather snapshot only. Never retain a
 * notification, authentication code or radio session in RTC memory. */
static RTC_DATA_ATTR weather175_t cached_sky;
static RTC_DATA_ATTR time_t sky_expiry;
static uint32_t pairing_started;
static uint32_t card_since;
static int battery_pct=-1;
static bool battery_charging;
static uint32_t battery_since;
static bool private_now(void);
static motion175_t motion;
static uint32_t angry_since,preview_since;
static uint32_t now(void) { return (uint32_t)(esp_timer_get_time()/1000); }
typedef struct {
    enum codol_mood mood;
    int takes;
    unsigned energy;
    bool active;
    unsigned pose;
    uint32_t pose_since;
    bool muted,preview,angry;
    uint32_t angry_since;
    int tx,ty;
    card175_t card;
    uint32_t card_since;
    int battery;
    bool charging;
    enum pelusa_gesture reaction;
    uint32_t reaction_since;
    phone175_t phone;
} view_t;
static QueueHandle_t views;
static TaskHandle_t owner;
static enum codol_mood mood;
static uint32_t since,pose_since;
static unsigned pose;
static enum pelusa_gesture reaction=PELUSA_GESTURES;

static void publish(void) {
    view_t v={mood,codol_kws_count(),vad.energy,vad.active && !vad.quiet,pose,pose_since,
              private_now(),preview,angry,angry_since,prefs.gestures?motion.tilt_x:0,prefs.gestures?motion.tilt_y:0,
              card,card_since,now()-battery_since<8000?battery_pct:-1,battery_charging,reaction,since,phone};
    xQueueOverwrite(views,&v);
}

static bool private_now(void) { return manual_mute || motion.muted || motion.down; }

/* Playback runs on the main task. Throttle IMU reads while filling DMA.
 * The manual mic switch still allows a deliberately requested summary. */
static bool stop_playback(void) {
    static uint32_t last;
    if(keypad175_busy()) return true;
    uint32_t t=now();
    if(t-last>=15) {
        last=t;
        lift175_sample(&motion);
    }
    return motion.down || motion.muted;
}

static void show_card(enum card175 kind) {
    card=(card175_t){.kind=kind,.what=approval.what};
    card_since=now();
    publish();
}

static void animate(void *unused) {
    (void)unused;
    uint16_t *pixels=heap_caps_malloc(480*480*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    ESP_ERROR_CHECK(pixels?ESP_OK:ESP_ERR_NO_MEM);
    uint16_t *crop=heap_caps_malloc(240*240*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    frame_stats_t stats={0};
    view_t v;
    for(;;) {
        xQueuePeek(views,&v,portMAX_DELAY);
        if(v.mood==REST) break;
        unsigned level=v.mood==SPEAKING ? audio175_volume() : v.energy;
        int64_t begin=esp_timer_get_time();
        uint32_t age=(uint32_t)(begin/1000)-v.reaction_since;
        unsigned mouth=v.mood==SPEAKING?codol_audio_mouth():0;
        enum face_damage damage=FACE_FULL;
        if(v.phone.page!=PHONE_NONE) {
            companion175_draw(pixels,&v.phone,now()-v.phone.since);
            stats=(frame_stats_t){.mood=READY,.started=begin,.origin=begin};
        } else if(v.card.kind!=CARD_NONE) {
            card175_draw(pixels,v.card,now()-v.card_since);
            stats=(frame_stats_t){.mood=READY,.started=begin,.origin=begin};
        } else if(v.mood==READY && v.pose) {
            gallery175_draw(pixels,v.pose,now()-v.pose_since);
            stats=(frame_stats_t){.mood=READY,.started=begin,.origin=begin};
        } else if(v.mood==READY && (v.muted || v.angry || v.preview)) {
            enum pelusa_gesture gesture=v.muted?PELUSA_DORMIR:v.angry?PELUSA_ENFADARSE:PELUSA_RESPIRAR;
            face_draw_gesture(pixels,gesture,v.angry?now()-v.angry_since:now());
            if(v.muted || (v.preview && !v.angry))
                letters(pixels,v.muted?"MICRO APAGADO":"TOCA PARA HABLAR",386,3,18,0xcefc);
            stats=(frame_stats_t){.mood=READY,.started=begin,.origin=begin};
        } else if(v.mood==READY && v.reaction!=PELUSA_GESTURES && age<REACTION_MS) {
            /* The birthday clip reaches its last pose after 1410 ms.
             * Show it at 1.5x. All seven clips stop before looping. */
            face_draw_gesture(pixels,v.reaction,v.reaction==PELUSA_CUMPLEANOS?age*3/2:age);
            stats=(frame_stats_t){.mood=READY,.started=begin,.origin=begin-age*1000};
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
        /* Only steady-state full redraws move the sprite. Keep incremental
         * voice frames, captions, outer halo and the gallery undisturbed. */
        if(!v.phone.page && v.card.kind==CARD_NONE && v.mood==READY && !v.pose && !v.muted) gravity175_draw(pixels,crop,v.tx,v.ty);
        if(!v.phone.page && v.card.kind==CARD_NONE && v.mood==READY && !v.pose && v.battery>=0)
            battery175_draw(pixels,v.battery,v.charging);
        int64_t drawn=esp_timer_get_time();
        ESP_ERROR_CHECK(panel175_draw(pixels,damage));
        int64_t end=esp_timer_get_time();
        if(v.phone.page) {
            bool sky=v.phone.page==PHONE_SKY || v.phone.page==PHONE_DEMO;
            int64_t spare=(sky?(v.preview?125000:66667):150000)-(end-begin);
            TickType_t wait=spare>0?pdMS_TO_TICKS(spare/1000):1;
            vTaskDelay(wait?wait:1);
            continue;
        }
        frame_sample(&stats,begin,drawn,end);
        frame_schedule(&stats,v.mood==SPEAKING?level>1:v.active);
        if(panel175_wait_voice(stats.fast,(uint32_t)(end-begin))) {
            stats.deadline=esp_timer_get_time();
            continue;
        }
        TickType_t ticks=pdMS_TO_TICKS(frame_wait_ms(&stats,esp_timer_get_time()));
        vTaskDelay(ticks?ticks:1);
    }
    heap_caps_free(crop);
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
    lift175_sleep(&motion);
    esp_err_t err=power175_sleep();
    /* A tap or USB plug-in may race the final transition. */
    if(err!=ESP_OK) {
        ESP_LOGE(TAG,"Reposo %s",esp_err_to_name(err));
        vTaskDelay(pdMS_TO_TICKS(500));
    }
    esp_restart();
}
static void close_audio(void) {
    if(audio_on) ESP_ERROR_CHECK(audio175_sleep());
    audio_on=false;
    memset(block,0,sizeof block);
    vad_reset(&vad);
}
static void stop_peripherals(void) {
    link175_close();
    keypad175_stop();
    if(views) {
        view_t stop={.mood=REST};
        xQueueOverwrite(views,&stop);
        ESP_ERROR_CHECK(ulTaskNotifyTake(pdTRUE,pdMS_TO_TICKS(1500))?ESP_OK:ESP_ERR_TIMEOUT);
        close_audio();
    }
    ESP_ERROR_CHECK(panel175_sleep());
}
static void shutdown_board(void) {
    stop_peripherals();
    (void)power175_shutdown();
    /* The AXP usually cuts power before this point. Some USB power paths
     * can stay live. Keep video and audio off until a fresh PWR press. */
    while(power175_pwr_down()) vTaskDelay(pdMS_TO_TICKS(40));
    while(!power175_pwr_down()) vTaskDelay(pdMS_TO_TICKS(60));
    while(power175_pwr_down()) vTaskDelay(pdMS_TO_TICKS(40));
    esp_restart();
}
static void standby(void) {
    stop_peripherals();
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
    reaction=PELUSA_GESTURES;
    battery_pct=-1;
    pose=0;
    card=(card175_t){0};
    phone=(phone175_t){0};
    angry=false;
    preview=false;
    mood=next;
    since=now();
    publish();
    ESP_LOGI(TAG,"estado=%d ejemplos=%d",(int)next,codol_kws_count());
}
static void open_audio(void) {
    if(audio_on) return;
    esp_err_t err=codol_audio_init();
    if(err!=ESP_OK) {
        ESP_LOGE(TAG,"Audio %s",esp_err_to_name(err));
        change(FAILURE);
        vTaskDelay(pdMS_TO_TICKS(4000));
        if(!usb_present()) standby();
        esp_restart();
    }
    audio_on=true;
}
static void prompt(enum codol_mood next) {
    if(private_now() || keypad175_busy()) return;
    open_audio();
    change(next);
    if(codol_audio_beep()!=ESP_OK) change(keypad175_busy()?READY:FAILURE);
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
static enum pelusa_gesture respond(size_t n) {
    if(n<4000 || private_now() || keypad175_busy()) { finish(); return PELUSA_GESTURES; }
    enum pelusa_gesture hint=PELUSA_GESTURES;
    bool played=false;
    esp_err_t result=ESP_OK;
    if(online) {
        change(THINKING);
        size_t count=REPLY;
        close_audio();
        result=voice_query_gesture(utterance,n,answer,&count,&hint);
        lift175_sample(&motion);
        if(result==ESP_OK && !private_now() && !keypad175_busy()) {
            open_audio();
            change(SPEAKING);
            result=codol_audio_play(answer,count);
            played=result==ESP_OK && prefs.volume;
        }
        memset(answer,0,REPLY*sizeof *answer);
    } else {
        change(SPEAKING);
        result=codol_audio_play(utterance,n);
    }
    if(keypad175_busy() || motion.down || motion.muted) result=ESP_OK;
    if(result!=ESP_OK) ESP_LOGE(TAG,"Respuesta %s",esp_err_to_name(result));
    change(result==ESP_OK?READY:FAILURE);
    return played && prefs.gestures && !private_now() && !keypad175_busy()?hint:PELUSA_GESTURES;
}
static void wake_word(size_t n) {
    float score=0;
    bool trained=codol_kws_count()==CODOL_KWS_MAX_TAKES;
    bool hit=trained?codol_kws_match(utterance,n,&score):
                     wake175_predict(utterance,n,&score)!=WAKE_OTHER;
    ESP_LOGI(TAG,"detector=%s valor=%.3f activado=%d",trained?"personal":"base",(double)score,hit);
    if(hit && usb_present()) prompt(LISTENING);
}

static void manual_privacy(void) {
    close_audio();
    finish();
    bool mute=!manual_mute;
    esp_err_t err=nvs_set_u8(nv,"mic_off",mute);
    if(err==ESP_OK) err=nvs_commit(nv);
    /* Fail closed for this session, including an unsuccessful unmute. */
    manual_mute=mute || err!=ESP_OK;
    show_card(err!=ESP_OK ? CARD_STORAGE : private_now()?CARD_MIC_OFF:CARD_MIC_ON);
}

static void daily_summary(void) {
    close_audio();
    finish();
    if(!online) { show_card(CARD_DISABLED); return; }
    show_card(CARD_LOADING);
    size_t count=REPLY;
    voice_day_t day={0};
    esp_err_t err=voice_summary(answer,&count,&day);
    lift175_sample(&motion);
    if(err==ESP_OK && !motion.down && !motion.muted && !keypad175_busy() && prefs.volume) {
        err=audio175_speaker_only();
        if(err==ESP_OK) {
            audio_on=true;
            change(SPEAKING);
            err=codol_audio_play(answer,count);
            close_audio();
        }
    }
    memset(answer,0,REPLY*sizeof *answer);
    finish();
    if(motion.down || motion.muted || keypad175_busy()) return;
    if(err!=ESP_OK) {
        show_card(err==ESP_ERR_NOT_SUPPORTED?CARD_DISABLED:
                  err==ESP_ERR_INVALID_STATE?CARD_AUTH:CARD_NETWORK);
    } else if(day.valid) {
        card_since=now();
        card=(card175_t){.kind=CARD_DAY,.day=day};
        publish();
    } else if(!prefs.volume) show_card(CARD_NETWORK);
}

static void ask_confirmation(enum confirm175 what) {
    close_audio();
    finish();
    approval=(confirmation175_t){.what=what,.since=now()};
    show_card(CARD_CONFIRM);
}

static void decide(enum confirm175 what,enum decision175 decision) {
    finish();
    if(decision==CANCEL175) { show_card(CARD_CANCEL); return; }
    if(what==DEMO_EMAIL || what==DEMO_MEETING) {
        /* Empremta is read-only. This exercise cannot send or edit anything. */
        show_card(CARD_DEMO_OK);
    } else if(what==CONFIRM_ERASE) {
        esp_err_t e=nvs_erase_key(nv,"wake");
        if((e==ESP_OK || e==ESP_ERR_NVS_NOT_FOUND) && nvs_commit(nv)==ESP_OK) {
            codol_kws_clear();
            show_card(CARD_ERASED);
        } else { load_profile(); show_card(CARD_STORAGE); }
    }
}

static void control(enum key175 key) {
    memset(utterance,0,ASK*sizeof *utterance);
    if(key==CLEAR_PROFILE) ask_confirmation(CONFIRM_ERASE);
    else if(key==ENROLL && pose) {
        /* A hold in gallery mode rehearses a confirmation without an account. */
        ask_confirmation(pose%2?DEMO_EMAIL:DEMO_MEETING);
    } else if(key==ENROLL && !private_now()) {
        training=true;
        codol_kws_clear();
        prompt(LEARNING);
    } else if(training || mood==LISTENING) finish();
    else if(manual_mute) show_card(CARD_MIC_OFF);
    else prompt(LISTENING);
}

static void open_sky(bool usb) {
    finish();
    uint32_t t=now();
    if(!usb) { preview=true; preview_since=t; }
    time_t ts=time(NULL);
    if(ts<sky_expiry && sky_expiry-ts<=SKY175_TTL/1000)
        phone=(phone175_t){.page=PHONE_SKY,.sky=cached_sky,.since=t};
    else companion175_demo(&phone,0,t);
    publish();
}

static bool pairing(void) {
    return phone.page==PHONE_PAIR || phone.page==PHONE_CHECK;
}
static void sync_phone(uint32_t t,bool usb,bool busy) {
    enum link175 link=link175_state();
    bool hidden=motion.down || motion.muted;
    if(link!=LINK_OFF && (!usb || hidden || link==LINK_LOST ||
       (link!=LINK_READY && (!pairing() || t-pairing_started>=90000)))) {
        link175_close();
        if(pairing() || phone.page==PHONE_NOTICE || phone.page==PHONE_OK)
            phone=(phone175_t){.page=hidden || !usb?PHONE_NONE:PHONE_FAILED,.since=t};
    } else if(link==LINK_CHECK && phone.page==PHONE_PAIR) {
        phone=(phone175_t){.page=PHONE_CHECK,.number=link175_digits(),.since=t};
    } else if(link==LINK_READY && pairing()) {
        phone=(phone175_t){.page=PHONE_OK,.since=t};
    }
    delivery175_t d;
    for(int i=0;i<4 && link175_take(&d);i++) {
        if(d.type=='W' || d.type=='w') {
            cached_sky=d.sky;
            sky_expiry=time(NULL)+SKY175_TTL/1000;
        }
        if(d.type=='X' && phone.page==PHONE_NOTICE) phone=(phone175_t){0};
        /* Never interrupt a voice turn, confirmation or menu. Drop a busy
         * notification now rather than disclosing it later. */
        if(!usb || hidden || busy || mood!=READY || card.kind || training || pose || approval.what) continue;
        if(d.type=='W') phone=(phone175_t){.page=PHONE_SKY,.sky=d.sky,.since=t};
        else if(d.type=='N') {
            phone=(phone175_t){.page=PHONE_NOTICE,.since=t};
            memcpy(phone.notice,d.text,sizeof d.text);
        }
    }
    if(!usb && (phone.page==PHONE_SKY || phone.page==PHONE_DEMO)) preview=true;
    if(phone.page && (hidden || !companion175_visible(&phone,t,usb))) {
        phone=(phone175_t){0};
        preview=false;
    }
}

static void button(enum button175_event event,bool usb) {
    if(event==BTN175_OFF) { shutdown_board(); return; }
    if(event==BTN175_MUTE) { manual_privacy(); return; }
    if(motion.down || motion.muted) return;
    if(event==BTN175_SKY || event==BTN175_PHONE) {
        if(mood!=READY || training) return;
        if(event==BTN175_SKY) { open_sky(usb); return; }
        finish();
        if(link175_state()!=LINK_OFF) { link175_close(); return; }
        if(!usb || !usb_present()) { show_card(CARD_USB); return; }
        bool ok=link175_open();
        pairing_started=now();
        phone=(phone175_t){.page=ok?PHONE_PAIR:PHONE_FAILED,.since=pairing_started,
                          .number=ok?link175_digits():0};
        publish();
    } else if(event==BTN175_PANEL) {
        if(!usb) { finish(); show_card(CARD_USB); }
        else if(mood==READY && !training && usb_present() && !keypad175_busy()) {
            close_audio();
            link175_close();
            portal175_request();
        }
    } else if(event==BTN175_GALLERY) {
        if(!usb) { finish(); show_card(CARD_USB); }
        else if(mood==READY && !training) {
            unsigned next=pose%GALLERY175+1;
            finish();
            pose=next;
            pose_since=now();
            publish();
        }
    } else if(event==BTN175_WAKE) {
        finish();
        battery_pct=power175_battery(&battery_charging);
        battery_since=now();
        if(!usb) { preview=true; preview_since=battery_since; }
        publish();
    } else if(event==BTN175_SUMMARY) daily_summary();
    else if(event==BTN175_TALK) control(TAP);
}

static void run(bool usb,enum boot175 mode) {
    uint32_t checked=now();
    /* Panel setup can outlast the first sample. Verify orientation again
     * before the first beep, including a remembered face-down latch. */
    lift175_sample(&motion);
    if(motion.down) motion.muted=true;
    if(mode==ASK_NOW && motion.muted && !motion.down) {
        while(motion.muted && !motion.down && now()-checked<380) {
            vTaskDelay(pdMS_TO_TICKS(8));
            lift175_sample(&motion);
        }
    }
    if(mode==ASK_NOW && !private_now() && !keypad175_busy()) prompt(LISTENING);
    else {
        change(READY);
        preview=(mode==PREVIEW || (mode==ASK_NOW && manual_mute)) && !usb && !motion.muted;
        if(power175_woke_pwr() && esp_reset_reason()==ESP_RST_POWERON) {
            battery_pct=power175_battery(&battery_charging);
            battery_since=now();
        }
        preview_since=now();
        publish();
    }
    controls175_t controls={.ignore=mode==ASK_NOW,.last_active=now()};
    size_t filled=0;
    for(;;) {
        uint32_t events=lift175_sample(&motion);
        if(!prefs.gestures) events&=MOTION_MUTE|MOTION_UNMUTE;
        uint32_t t=now();
        if(t-checked>=180) {
            usb=usb_present();
            checked=t;
            if(usb) preview=false;
        }
        if(angry && t-angry_since>=2000) angry=false;
        /* A touch begun in the gallery must never turn into enrollment
         * because its six-second preview expired before finger-up. */
        if(pose && !controls.held && t-pose_since>=6000) pose=0;
        enum button175_event side=keypad175_next();
        bool busy=keypad175_busy();
        if(side==BTN175_OFF) shutdown_board();
        bool touch=false;
        bool touch_ok=panel175_touch(&touch)==ESP_OK;
        if(reaction!=PELUSA_GESTURES && (t-since>=REACTION_MS || !usb || private_now() ||
           touch || busy || side!=BTN175_NONE || (events&MOTION_SHAKE))) {
            reaction=PELUSA_GESTURES;
            publish();
        }
        if(!touch_ok) controls=(controls175_t){.ignore=true,.last_active=t};
        if(controls.held && !touch) usb=usb_present();
        bool had_page=phone.page!=PHONE_NONE;
        sync_phone(t,usb,busy || touch || controls.held);
        if(had_page && !phone.page && (touch || controls.held))
            controls=(controls175_t){.ignore=true,.last_active=t};
        if(approval.what!=CONFIRM_NONE) {
            enum confirm175 what=approval.what;
            bool cancel=!touch_ok || touch || !usb || motion.down || motion.muted || power175_pwr_down();
            if(side==BTN175_TALK && !usb_present()) cancel=true;
            enum decision175 result=confirmation175_poll(&approval,t,!busy,cancel,side);
            if(result!=WAIT175) {
                decide(what,result);
                controls=(controls175_t){.ignore=true,.last_active=t};
            }
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        if(events&MOTION_MUTE) {
            close_audio();
            finish();
        }
        if(side!=BTN175_NONE || busy) {
            /* Neither the contact noise nor a half-recorded question can
             * reach the network. A second press may still mean summary. */
            filled=0;
            if(audio_on) {
                close_audio();
                memset(utterance,0,ASK*sizeof *utterance);
            }
            controls=(controls175_t){.ignore=true,.last_active=t};
            if(side!=BTN175_NONE) {
                bool was_pairing=pairing();
                if(was_pairing) link175_close();
                phone=(phone175_t){0};
                if(!was_pairing || side==BTN175_MUTE) button(side,usb_present());
                publish();
            }
            vTaskDelay(pdMS_TO_TICKS(8));
            continue;
        }
        if(motion.muted || motion.down || (events&MOTION_UNMUTE)) {
            filled=0;
            if(audio_on) close_audio();
            if(mood!=READY || vad.active || card.kind || pose) finish();
            if(motion.muted && !usb) standby();
            controls=(controls175_t){.ignore=true,.last_active=t};
            publish();
            vTaskDelay(pdMS_TO_TICKS(8));
            continue;
        }
        if(!usb && (events&MOTION_TABLE)) standby();
        if(preview && !phone.page && t-preview_since>=8000) preview=false;
        if(card.kind && t-card_since>=(card.kind==CARD_DAY?8000u:2500u)) change(READY);
        enum key175 key=controls175_feed(&controls,t,touch,usb);
        if(key==HOLDING) { filled=0; vad_reset(&vad); vTaskDelay(pdMS_TO_TICKS(8)); continue; }
        if(key!=NO_KEY && phone.page) {
            filled=0;
            if(pairing()) link175_close();
            if(phone.page==PHONE_DEMO && key==TAP) {
                companion175_demo(&phone,phone.number+1,t);
            } else if(phone.page==PHONE_SKY && key==TAP) {
                companion175_demo(&phone,0,t);
            } else {
                phone=(phone175_t){0};
                preview=false;
            }
            publish();
            continue;
        }
        if(key!=NO_KEY) { filled=0; control(key); continue; }
        if(pairing() || (!usb && phone.page)) {
            filled=0;
            if(audio_on) close_audio();
            publish();
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }
        enum action175 act=(preview || card.kind)?KEEP:mode175_tick(mood,usb,vad.active,training,t-since);
        if(act==STANDBY) standby();
        if(act==END_TURN) { filled=0; finish(); continue; }
        if(act==RETRY_TAKE) { filled=0; prompt(LEARNING); continue; }
        if(manual_mute || card.kind) {
            filled=0;
            publish();
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        if(mood==READY && !controls.ignore) {
            if(events&MOTION_DOUBLE) {
                filled=0;
                prompt(LISTENING);
                controls=(controls175_t){.ignore=true,.last_active=now()};
                continue;
            }
            if(events&MOTION_SHAKE) {
                pose=0;
                angry=true;
                angry_since=t;
                filled=0;
                vad_reset(&vad);
            }
        }
        publish();
        if(preview) {
            /* No I2S, network, or keyword detection for a glance. */
            vTaskDelay(pdMS_TO_TICKS(8));
            continue;
        }
        open_audio();
        /* One 10 ms DMA block per IMU sample, two per 20 ms VAD frame. */
        esp_err_t err=codol_audio_read(block+filled,FRAME/2);
        if(err==ESP_ERR_INVALID_RESPONSE) {
            filled=0;
            vad_reset(&vad);
            if(mood==LISTENING||mood==LEARNING) change(FAILURE);
            memset(utterance,0,ASK*sizeof *utterance);
            continue;
        }
        ESP_ERROR_CHECK(err);
        filled+=FRAME/2;
        if(filled<FRAME) continue;
        filled=0;
        if(mood==FAILURE) continue;
        bool question=mood==LISTENING;
        if(!question && mood!=LEARNING && !mode175_wake_mic(mood,usb)) continue;
        size_t cap=question?ASK:CODOL_KWS_MAX_SAMPLES;
        size_t n=(question?vad_feed:vad_feed_wake)(&vad,block,utterance,cap);
        if(n) {
            /* Check the latest orientation before sending audio. */
            lift175_sample(&motion);
            if(private_now() || keypad175_busy()) {
                if(motion.muted) close_audio();
                finish();
                continue;
            }
            enum pelusa_gesture hint=PELUSA_GESTURES;
            if(mood==LEARNING) learn(n);
            else if(question) hint=respond(n);
            else wake_word(n);
            memset(utterance,0,cap*sizeof *utterance);
            usb=usb_present();
            checked=now();
            /* READY continues listening on USB. Never defer sleep for a gesture. */
            if(usb && hint!=PELUSA_GESTURES) reaction=hint;
        }
    }
}

void app_main(void) {
    ESP_ERROR_CHECK(power175_init());
    bool usb=usb_present();
    bool maintenance=portal175_requested() && usb;
    bool trial=esp_reset_reason()!=ESP_RST_DEEPSLEEP && ota175_trial();
    bool from_power=power175_woke_pwr(), from_boot=power175_woke_boot();
    bool side=from_power || from_boot;
    if(side && !maintenance) keypad175_start(from_power && esp_reset_reason()==ESP_RST_DEEPSLEEP,from_boot);
    enum boot175 mode=lift175_boot(&motion,usb,esp_sleep_get_wakeup_cause()==ESP_SLEEP_WAKEUP_TIMER,
                                  power175_woke_touch() || side,power175_woke_motion());
    if(side) mode=usb?DESK:PREVIEW; /* A key never implies an open microphone. */
    if(mode==PROBE_SLEEP) sleep_or_restart();
    ESP_ERROR_CHECK(panel175_touch_init(power175_bus()));
    ESP_ERROR_CHECK(panel175_init(power175_bus()));
    esp_log_level_set("*",ESP_LOG_INFO);
    esp_err_t nv_err=nvs_flash_init();
    if(!trial && (nv_err==ESP_ERR_NVS_NO_FREE_PAGES || nv_err==ESP_ERR_NVS_NEW_VERSION_FOUND)) {
        ESP_ERROR_CHECK(nvs_flash_erase()); /* Còdol NVS only */
        nv_err=nvs_flash_init();
    }
    ESP_ERROR_CHECK(nv_err);
    ESP_ERROR_CHECK(nvs_open("codol175",NVS_READWRITE,&nv));
    uint8_t muted=0;
    esp_err_t read=nvs_get_u8(nv,"mic_off",&muted);
    manual_mute=muted!=0 || (read!=ESP_OK && read!=ESP_ERR_NVS_NOT_FOUND);
    prefs=prefs175_load(nv);
    lift175_enable(prefs.lift);
    audio175_set_volume(prefs.volume);
    ESP_ERROR_CHECK(panel175_brightness(prefs.brightness));
    if(trial) {
        /* Do not accept the new slot before core peripherals, PSRAM, NVS
         * and the real LCD transfer path have passed their boot checks. */
        uint16_t *test=heap_caps_calloc(480*480,sizeof *test,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
        ESP_ERROR_CHECK(test?ESP_OK:ESP_ERR_NO_MEM);
        bool finger=false;
        ESP_ERROR_CHECK(panel175_touch(&finger));
        face_draw_gesture(test,PELUSA_EXITO,0);
        ESP_ERROR_CHECK(panel175_draw(test,FACE_FULL));
        heap_caps_free(test);
        ESP_ERROR_CHECK(ota175_confirm_boot());
    }
    if(mode==COLD_SLEEP) standby();
    online=settings175_load();
    if(maintenance && !trial && usb_present()) {
        portal175_run(nv,prefs);
        esp_restart();
    }
    load_profile();
    ESP_LOGI(TAG,"Modo %s, %s",usb?"USB":"bateria",online?"IA":"eco");
    utterance=heap_caps_calloc(ASK,sizeof *utterance,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(online) answer=heap_caps_calloc(REPLY,sizeof *answer,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    ESP_ERROR_CHECK(utterance && (!online || answer)?ESP_OK:ESP_ERR_NO_MEM);
    keypad175_start(false,false);
    audio175_interrupt_when(stop_playback);
    owner=xTaskGetCurrentTaskHandle();
    views=xQueueCreate(1,sizeof(view_t));
    ESP_ERROR_CHECK(views?ESP_OK:ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(xTaskCreatePinnedToCore(animate,"pelusa",6144,NULL,3,NULL,1)==pdPASS?ESP_OK:ESP_ERR_NO_MEM);
    run(usb_present(),mode);
}
