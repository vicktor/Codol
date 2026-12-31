/* Còdol, Waveshare ESP32-S3-Touch-AMOLED-1.75C. No BOX pin mappings. */
#include <stdio.h>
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
#include "os175.h"
#include "listen02.h"
#include "life02.h"
#include "pitch03.h"
#include "coat03.h"
#include "report02.h"
#include "driver/temperature_sensor.h"
#include "esp_flash.h"
#include "qmi175.h"
#include <sys/time.h>
#include <stdatomic.h>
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
static os175_t os;
static os175_touch_t pointer;
static life02_t life;
static options02_t options;
static uint8_t pack[20]={'K'};
static pitch03_t pitch;
static voice_action_t prepared;
static bool sensitive;
static RTC_DATA_ATTR uint8_t remembered;
static RTC_DATA_ATTR uint32_t last_birthday;
static void ask_confirmation(enum confirm175 what);
static listen02_t detector;
static follow02_t follow;
static uint32_t reply_id,armed_id,armed_at,dictation_id;
static uint8_t dictate;
static bool personal_turn,voice_cancelled,played_stream,wait_release;
static bool network_turn,usb_turn;
static atomic_uint requested_light;
static uint32_t reaction_at;
static delivery175_t pending;
static atomic_uint total_frames,fps10;
static unsigned ambient_floor=80;
static RTC_DATA_ATTR os175_saved_t suspended;
static RTC_DATA_ATTR os175_timers_t deadlines;
static RTC_DATA_ATTR uint32_t probes,screen_wakes,last_sleep,sleep_seconds,active_seconds;
static uint32_t active_at;
static uint8_t sequence[8],sequence_size,sequence_pos;
static uint32_t sequence_at;
static void handle_action(enum os_action175 a,bool usb);
static void record_report(void);
static bool usb_present(void);
static void dismiss_link(void);
static void stop_session(void) {
    follow=(follow02_t){0};
    personal_turn=false;
    dictate=0;
    dictation_id=0;
    voice_forget();
}
/* Deep sleep retains weather, counters and timer state. Never retain a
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
    os175_t os;
    bool desktop,follow;
    enum effect02 effect;
    unsigned variant;
    uint32_t fur,accent;
} view_t;
static uint32_t rgb03(const uint8_t *p) {
    return ((uint32_t)p[0]<<16)|((uint32_t)p[1]<<8)|p[2];
}
static QueueHandle_t views;
static TaskHandle_t owner;
static enum codol_mood mood;
static uint32_t since,pose_since;
static unsigned pose;
static enum pelusa_gesture reaction=PELUSA_GESTURES;

static void publish(void) {
    bool desktop=mood==READY && !card.kind && !phone.page && !pose &&
                 !motion.muted && !motion.down && !angry && os175_visible(&os) &&
                 (os.page!=OS_HOME || (reaction==PELUSA_GESTURES && !preview));
    view_t v={mood,codol_kws_count(),vad.energy,vad.active && !vad.quiet,pose,pose_since,
              private_now(),preview,angry,angry_since,prefs.gestures?motion.tilt_x:0,prefs.gestures?motion.tilt_y:0,
              card,card_since,now()-battery_since<8000?battery_pct:-1,battery_charging,reaction,reaction_at,phone,
              os,desktop,follow.active,life.effect,pack[1],rgb03(pack+2),rgb03(pack+5)};
    xQueueOverwrite(views,&v);
}

static bool private_now(void) { return manual_mute || motion.muted || motion.down; }

/* Playback runs on the main task. Throttle IMU reads while filling DMA.
 * The manual mic switch still allows a deliberately requested summary. */
static bool stop_playback(void) {
    static uint32_t last;
    if(keypad175_busy() || voice_cancelled) return true;
    uint32_t t=now();
    if(t-last>=15) {
        last=t;
        lift175_sample(&motion);
        if(network_turn && (personal_turn || dictate) && link175_state()!=LINK_READY)
            voice_cancelled=true;
        if(network_turn && usb_turn && !usb_present()) voice_cancelled=true;
        bool touch=false;
        if(network_turn && panel175_touch(&touch)==ESP_OK && touch) {
            voice_cancelled=true;
            wait_release=true;
        }
    }
    return voice_cancelled || motion.down || motion.muted;
}

static void show_card(enum card175 kind) {
    card=(card175_t){.kind=kind,.what=approval.what};
    if(kind==CARD_CONFIRM && approval.what==CONFIRM_DEVICE) {
        memcpy(card.text,prepared.preview,sizeof card.text);
        card.title=!strcmp(prepared.kind,"light")?"ILUMINACION":
                   !strcmp(prepared.kind,"cover")?"PERSIANA":
                   !strcmp(prepared.kind,"climate")?"TEMPERATURA":
                   !strcmp(prepared.kind,"reminder")?"RECORDATORIO":"MEMORIA";
    }
    if(kind==CARD_CONFIRM && approval.what==CONFIRM_PACK) {
        const uint8_t *b=(const uint8_t *)pending.text;
        snprintf(card.text,sizeof card.text,"%-18s%-18s%-18s%-18s",
                 b[9]?"ASISTENTE SI":"ASISTENTE NO",b[10]?"MEMORIA SI":"MEMORIA NO",
                 b[11]?"PERFIL DE VOZ SI":"PERFIL DE VOZ NO",
                 b[8]==1?"BRISA":b[8]==2?"XISPA":b[8]==3?"SAVI":"PELUSA");
    }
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
    os175_cache_t cache={0};
    for(;;) {
        xQueuePeek(views,&v,portMAX_DELAY);
        if(v.mood==REST) break;
        /* Only the panel owner writes commands between completed DMA transfers. */
        static unsigned applied;
        unsigned level_request=atomic_load(&requested_light);
        if(level_request && level_request!=applied && panel175_brightness(level_request)==ESP_OK)
            applied=level_request;
        if(!v.desktop) cache.valid=false;
        else if(!os175_redraw(&cache,&v.os,now())) {
            vTaskDelay(pdMS_TO_TICKS(40));
            continue;
        }
        unsigned level=v.mood==SPEAKING ? audio175_volume() : v.energy;
        int64_t begin=esp_timer_get_time();
        uint32_t age=(uint32_t)(begin/1000)-v.reaction_since;
        unsigned mouth=v.mood==SPEAKING?codol_audio_mouth():0;
        enum face_damage damage=FACE_FULL;
        if(v.desktop) {
            os175_draw(pixels,&v.os,now());
            stats=(frame_stats_t){.mood=READY,.started=begin,.origin=begin};
        } else if(v.phone.page!=PHONE_NONE) {
            companion175_draw(pixels,&v.phone,now()-v.phone.since);
            stats=(frame_stats_t){.mood=READY,.started=begin,.origin=begin};
        } else if(v.card.kind!=CARD_NONE) {
            if(v.card.kind==CARD_CONFIRM && (v.card.what==CONFIRM_DEVICE || v.card.what==CONFIRM_PACK))
                companion175_action(pixels,v.card.text,v.card.what==CONFIRM_PACK?"CAMBIAR PERFIL":v.card.title,true);
            else if(v.card.kind==CARD_RESULT) companion175_action(pixels,v.card.text,"RESPUESTA",false);
            else card175_draw(pixels,v.card,now()-v.card_since);
            stats=(frame_stats_t){.mood=READY,.started=begin,.origin=begin};
        } else if(v.mood==READY && v.pose) {
            gallery175_draw(pixels,v.pose,now()-v.pose_since);
            stats=(frame_stats_t){.mood=READY,.started=begin,.origin=begin};
        } else if(v.mood==READY && (v.muted || v.angry || v.preview)) {
            enum pelusa_gesture gesture=v.muted?PELUSA_DORMIR:v.angry?PELUSA_ENFADARSE:PELUSA_RESPIRAR;
            face_draw_gesture(pixels,gesture,v.angry?now()-v.angry_since:now());
            if(v.angry) life02_draw(pixels,FX_DIZZY,now()-v.angry_since);
            if(v.muted || (v.preview && !v.angry))
                letters(pixels,v.muted?"MICRO APAGADO":"TOCA PARA HABLAR",386,3,18,0xcefc);
            stats=(frame_stats_t){.mood=READY,.started=begin,.origin=begin};
        } else if(v.mood==READY && v.reaction!=PELUSA_GESTURES && age<REACTION_MS) {
            /* The birthday clip reaches its last pose after 1410 ms.
             * Show it at 1.5x. All seven clips stop before looping. */
            face_draw_gesture(pixels,v.reaction,v.reaction==PELUSA_CUMPLEANOS?age*3/2:age);
            life02_draw(pixels,v.effect,age);
            stats=(frame_stats_t){.mood=READY,.started=begin,.origin=begin-(int64_t)age*1000};
        } else if(v.mood==READY && frame_continues(&stats,READY,begin) &&
                  stats.origin && begin-stats.origin>=10000000) {
            /* Avoid permanent lettering on the AMOLED during long USB sessions. */
            stats.started=begin;
            face_draw_gesture(pixels,PELUSA_RESPIRAR,(uint32_t)((begin-stats.origin)/1000));
        } else {
            damage=frame_render_with_mouth(&stats,pixels,v.mood,begin,level,v.takes,mouth);
            const char *labels[MOODS]={"",v.takes==3?"TU FRASE":"HOLA CODOL",
                online?"ESCUCHO  IA":"ESCUCHO  ECO","CONSULTA IA",online?"VOZ IA":"ECO LOCAL","TU FRASE","OTRA VEZ"};
            letters(pixels,v.follow?"TE ESCUCHO":labels[v.mood],407,3,18,0xcefc);
        }
        if(!v.desktop && !v.phone.page && (v.card.kind==CARD_NONE || v.card.kind==CARD_WASH))
            coat03_frame(pixels,v.variant,v.fur,v.accent,damage);
        /* Only steady-state full redraws move the sprite. Keep incremental
         * voice frames, captions, outer halo and the gallery undisturbed. */
        if(!v.desktop && !v.phone.page && v.card.kind==CARD_NONE && v.mood==READY && !v.pose && !v.muted && !v.angry && v.reaction==PELUSA_GESTURES) gravity175_draw(pixels,crop,v.tx,v.ty);
        if(!v.desktop && !v.phone.page && v.card.kind==CARD_NONE && v.mood==READY && !v.pose && v.battery>=0)
            battery175_draw(pixels,v.battery,v.charging);
        int64_t drawn=esp_timer_get_time();
        ESP_ERROR_CHECK(panel175_draw(pixels,damage));
        int64_t end=esp_timer_get_time();
        static int64_t measured;
        static uint32_t count;
        atomic_fetch_add(&total_frames,1);
        if(!measured) measured=end;
        count++;
        if(end-measured>=1000000) {
            atomic_store(&fps10,(uint32_t)(count*10000000ULL/(end-measured)));
            measured=end; count=0;
        }
        if(v.phone.page || v.desktop) {
            bool sky=(v.desktop && v.os.page==OS_HOME && v.os.saved.desk==2) ||v.phone.page==PHONE_SKY || v.phone.page==PHONE_DEMO;
            int64_t spare=(sky?(!v.os.usb?125000:66667):v.desktop?(!v.os.usb?200000:125000):150000)-(end-begin);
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
    last_sleep=(uint32_t)time(NULL);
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
    stop_session();
    dismiss_link();
    remembered=life.warmth;
    last_birthday=life.day;
    suspended=os.saved;
    deadlines=os.timers;
    active_seconds+=(now()-active_at)/1000;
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
    if(next==LISTENING || next==LEARNING) vad.noise=ambient_floor;
    if(next!=READY) {
        sequence_size=0;
        os175_home(&os);
    }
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
    voice_cancelled=false;
    open_audio();
    change(next);
    if(codol_audio_beep()!=ESP_OK) {
        stop_session();
        change(keypad175_busy()?READY:FAILURE);
    }
    since=now();
}
static void load_profile(void) {
    codol_kws_clear();
    pitch=(pitch03_t){0};
    size_t bytes=sizeof pitch;
    if(!pack[11] || nvs_get_blob(nv,"pitch03",&pitch,&bytes)!=ESP_OK || bytes!=sizeof pitch || !pitch03_ready(&pitch))
        pitch=(pitch03_t){0};
    bytes=sizeof blob;
    if(nvs_get_blob(nv,"wake",blob,&bytes)==ESP_OK &&
       (!codol_kws_import(blob,bytes) || codol_kws_count()!=CODOL_KWS_MAX_TAKES))
        codol_kws_clear();
    memset(blob,0,sizeof blob);
}
static void finish(void) {
    stop_session();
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
    if(pack[11]) pitch.hz[codol_kws_count()-1]=pitch03_estimate(utterance,n);
    if(codol_kws_count()<CODOL_KWS_MAX_TAKES) { prompt(LEARNING); return; }
    size_t bytes=codol_kws_export(blob,sizeof blob);
    bool ok=bytes && nvs_set_blob(nv,"wake",blob,bytes)==ESP_OK;
    if(ok && pack[11]) ok=nvs_set_blob(nv,"pitch03",&pitch,sizeof pitch)==ESP_OK;
    ok=ok && nvs_commit(nv)==ESP_OK;
    memset(blob,0,sizeof blob);
    training=false;
    if(!ok) load_profile();
    if(ok) detector=(listen02_t){0};
    change(ok?READY:FAILURE);
    if(ok && pack[11] && !pitch03_ready(&pitch)) show_card(CARD_RETRAIN);
}
static voice_options_t voice_opts(void) {
    return (voice_options_t){.provider=options.provider,.voice=options.voice,.style=options.style,
                             .cancel=stop_playback};
}
static esp_err_t hear_stream(const int16_t *pcm,size_t n,bool first,bool last) {
    if(private_now() || stop_playback()) return ESP_ERR_INVALID_STATE;
    if(first) {
        esp_err_t e=codol_audio_init();
        if(e!=ESP_OK) return e;
        audio_on=true;
        audio175_echo(ambient_floor,options.conversation && !personal_turn && prefs.volume);
        change(SPEAKING);
        played_stream=true;
    }
    return audio175_chunk(pcm,n,first,last);
}
static void dictate_text(size_t n,voice_options_t *opt) {
    char text[VOICE_DICTATION_BYTES+1]={0};
    uint8_t mode=dictate;
    uint32_t id=dictation_id;
    esp_err_t e=voice_dictate(utterance,n,text,sizeof text,opt);
    network_turn=false;
    bool cancelled=voice_cancelled || private_now() || keypad175_busy() ||
                   link175_state()!=LINK_READY || !usb_present();
    voice_cancelled=false;
    finish();
    if(!cancelled) {
        if(e!=ESP_OK || !text[0]) show_card(CARD_NETWORK);
        else if(mode==2) {
            if(strlen(text)>56) show_card(CARD_LONG);
            else if(id) { link175_reply(id,text); show_card(CARD_DRAFT); }
        } else {
            os175_line(&os,OS_LINE_DICTATED,text,strlen(text));
            os.page=OS_NOTES;
            os.since=now();
            os.slide=0;
            publish();
        }
    }
    memset(text,0,sizeof text);
}
static enum pelusa_gesture respond(size_t n) {
    if((dictate || personal_turn) && (!usb_present() || link175_state()!=LINK_READY)) {
        finish();
        return PELUSA_GESTURES;
    }
    if(n<4000 || private_now() || keypad175_busy()) { finish(); return PELUSA_GESTURES; }
    enum pelusa_gesture hint=PELUSA_GESTURES;
    bool played=false,again=false,interrupted=false;
    esp_err_t result=ESP_OK;
    follow.active=false;
    if(online) {
        change(THINKING);
        size_t count=REPLY;
        close_audio();
        voice_options_t opt=voice_opts();
        usb_turn=usb_present();
        network_turn=true;
        voice_cancelled=false;
        played_stream=false;
        if(dictate) {
            if(usb_turn && link175_state()==LINK_READY) dictate_text(n,&opt);
            else { network_turn=false; finish(); }
            return PELUSA_GESTURES;
        }
        bool usb=usb_turn;
        bool allow=personal_turn && usb && link175_state()==LINK_READY;
        if(personal_turn && !allow) {
            network_turn=false;
            finish();
            return PELUSA_GESTURES;
        }
        voice_action_t proposal={0};
        opt.assistant=usb && pack[9];
        opt.persona=pack[8];
        opt.memory=allow && pack[10];
        opt.action=&proposal;
        opt.personal=allow?options.personal:0;
        opt.followup=usb && options.conversation && !allow;
        opt.play=usb?hear_stream:NULL;
        result=voice_turn(utterance,n,answer,&count,&hint,&opt);
        interrupted=audio175_interrupted();
        if(played_stream) close_audio(); /* abort also turns off PA */
        lift175_sample(&motion);
        if(result==ESP_OK && !voice_cancelled && !private_now() && !keypad175_busy()) {
            if(!usb) {
                result=audio175_speaker_only();
                if(result==ESP_OK) {
                    audio_on=true;
                    change(SPEAKING);
                    result=codol_audio_play(answer,count);
                    close_audio();
                } else (void)audio175_sleep();
            }
            played=result==ESP_OK && prefs.volume;
        }
        network_turn=false;
        memset(answer,0,REPLY*sizeof *answer);
        if(result==ESP_OK && proposal.id[0] && !interrupted && !stop_playback() && usb_present()
                && (!allow || link175_state()==LINK_READY)) {
            prepared=proposal;
            sensitive=allow;
            ask_confirmation(CONFIRM_DEVICE);
            return PELUSA_GESTURES;
        }
        again=opt.followup && (played || interrupted) && !voice_goodbye() &&
            !voice_cancelled && !private_now() && !keypad175_busy() && usb_present();
    } else {
        change(SPEAKING);
        result=codol_audio_play(utterance,n);
    }
    if(interrupted || voice_cancelled || keypad175_busy() || motion.down || motion.muted) result=ESP_OK;
    voice_cancelled=false;
    if(result!=ESP_OK) ESP_LOGE(TAG,"Respuesta %s",esp_err_to_name(result));
    if(again) {
        /* Do not upload audio sampled during playback. A fresh, clearly
         * indicated turn starts after the output path is physically closed. */
        open_audio();
        if(interrupted) (void)codol_audio_beep();
        follow=(follow02_t){.active=true,.since=now()};
        change(LISTENING);
        return PELUSA_GESTURES;
    }
    stop_session();
    change(result==ESP_OK?READY:FAILURE);
    return played && prefs.gestures && !private_now() && !keypad175_busy()?hint:PELUSA_GESTURES;
}
static void wake_word(size_t n) {
    float score=0;
    bool trained=codol_kws_count()==CODOL_KWS_MAX_TAKES;
    bool hit;
    if(trained) {
        codol_kws_sensitivity(options.sensitivity==1?CODOL_STRICT:options.sensitivity==2?
                              CODOL_SENSITIVE:CODOL_AUTO);
        hit=codol_kws_match(utterance,n,&score);
        /* A supervised adjustment cannot bypass the second-template check. */
        if(detector.bias>0) hit=hit && score>=codol_kws_threshold()+detector.bias*.01f;
        else if(detector.bias<0 && !hit && codol_kws_last_reason()==CODOL_KWS_MISMATCH &&
                codol_kws_runner_up()>=0.68f && score>=0.71f &&
                score>=codol_kws_threshold()+detector.bias*.01f) hit=true;
    } else {
        hit=wake175_detect(utterance,n,&score,listen02_threshold(&detector,options.sensitivity))!=WAKE_OTHER;
    }
    if(hit && trained && pack[11] && pitch03_ready(&pitch))
        hit=pitch03_near(&pitch,pitch03_estimate(utterance,n));
    listen02_record(&detector,hit,score,now());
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
    if(!online || !options.personal) { show_card(CARD_DISABLED); return; }
    show_card(CARD_LOADING);
    size_t count=REPLY;
    voice_day_t day={0};
    voice_options_t opt=voice_opts();
    opt.personal=options.personal;
    network_turn=true;
    personal_turn=usb_turn=true;
    voice_cancelled=false;
    esp_err_t err=voice_digest(answer,&count,&day,&opt);
    if(link175_state()!=LINK_READY || !usb_present()) voice_cancelled=true;
    if(voice_cancelled) err=ESP_ERR_INVALID_STATE;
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
    network_turn=false;
    if(link175_state()!=LINK_READY || !usb_present()) voice_cancelled=true;
    memset(answer,0,REPLY*sizeof *answer);
    finish();
    if(voice_cancelled) { voice_cancelled=false; return; }
    if(motion.down || motion.muted || keypad175_busy()) return;
    if(err!=ESP_OK) {
        show_card(err==ESP_ERR_NOT_SUPPORTED?CARD_DISABLED:
                  err==ESP_ERR_INVALID_STATE?CARD_AUTH:CARD_NETWORK);
    } else if(day.valid) {
        card_since=now();
        card=(card175_t){.kind=CARD_DAY,.day=day,.scope=options.personal};
        publish();
    } else if(!prefs.volume) show_card(CARD_NETWORK);
}

static void ask_confirmation(enum confirm175 what) {
    close_audio();
    finish();
    approval=(confirmation175_t){.what=what,.since=now()};
    show_card(CARD_CONFIRM);
}

static void accept_change(enum confirm175 what);
static void decide(enum confirm175 what,enum decision175 decision) {
    finish();
    if(what==CONFIRM_DEVICE) {
        voice_action_t action=prepared;
        prepared=(voice_action_t){0};
        bool needs_link=sensitive;
        sensitive=false;
        if(decision!=ACCEPT175 || !pack[9] || !action.id[0] || private_now() ||
           !usb_present() || (needs_link && link175_state()!=LINK_READY)) {
            show_card(CARD_CANCEL);
            return;
        }
        voice_options_t opt=voice_opts();
        opt.assistant=true;
        network_turn=usb_turn=true;
        personal_turn=needs_link;
        voice_cancelled=false;
        change(THINKING);
        char result[109]={0};
        esp_err_t err=voice_approve(action.id,result,&opt);
        network_turn=false;
        bool ok=err==ESP_OK && !voice_cancelled && !private_now() && usb_present()
            && (!needs_link || link175_state()==LINK_READY);
        voice_cancelled=false;
        finish();
        if(ok) {
            card=(card175_t){.kind=CARD_RESULT};
            memcpy(card.text,result,sizeof result);
            card_since=now();
            publish();
        } else if(!private_now()) show_card(CARD_UNCERTAIN);
        return;
    }
    if(decision==CANCEL175) { pending=(delivery175_t){0}; show_card(CARD_CANCEL); return; }
    if(what>=CONFIRM_PACK) { accept_change(what); return; }
    if(what==DEMO_EMAIL || what==DEMO_MEETING) {
        /* Empremta is read-only. This exercise cannot send or edit anything. */
        show_card(CARD_DEMO_OK);
    } else if(what==CONFIRM_ERASE) {
        pitch=(pitch03_t){0};
        esp_err_t e=nvs_erase_key(nv,"pitch03");
        if(e==ESP_OK || e==ESP_ERR_NVS_NOT_FOUND) e=nvs_erase_key(nv,"wake");
        if((e==ESP_OK || e==ESP_ERR_NVS_NOT_FOUND) && nvs_commit(nv)==ESP_OK) {
            codol_kws_clear();
            detector=(listen02_t){0};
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
static void dismiss_link(void) {
    link175_close();
    os.linked=false;
    os175_forget(&os);
    if(card.kind==CARD_DAY) card=(card175_t){0};
    armed_id=reply_id=0;
    pending=(delivery175_t){0};
    sequence_size=0;
    if(dictate || personal_turn) { close_audio(); finish(); }
}
static unsigned hour_here(void) {
    int64_t local=(int64_t)os.epoch+os.saved.local_q*900;
    return (unsigned)((local/3600+24)%24);
}
static bool quiet_now(void) {
    if(options.quiet_from==options.quiet_to) return false;
    return os.epoch<1704067200u || wire02_is_quiet(options,hour_here());
}
static void react(enum pelusa_gesture g,enum effect02 effect) {
    reaction=g;
    reaction_at=now();
    life.effect=effect;
}
static void notify_event(unsigned kind) {
    if(!options.proactive || quiet_now() || !prefs.gestures || private_now() ||
        os.page!=OS_HOME || vad.active || phone.page || card.kind || reaction!=PELUSA_GESTURES) return;
    static uint32_t previous;
    if(previous && now()-previous<30000) return;
    static const enum pelusa_gesture cues[]={PELUSA_GESTURES,PELUSA_SALUDAR,
        PELUSA_CALENDARIO,PELUSA_CORREO,PELUSA_CUMPLEANOS,PELUSA_DUDA};
    if(kind>0 && kind<=5) {
        react(cues[kind],kind==5?FX_RAIN:FX_NONE);
        previous=now();
    }
}
static uint32_t clock_mark;
static void sync_clock(uint32_t old,uint32_t epoch,uint32_t t) {
    os175_set_time(&os,old,epoch);
    if(sky_expiry>old && sky_expiry-old<=1800) sky_expiry=epoch+(sky_expiry-old);
    else sky_expiry=0;
    clock_mark=t;
}
static void incoming(delivery175_t *d,uint32_t t,bool busy) {
    const uint8_t *b=(const uint8_t *)d->text;
    if(d->type=='X') {
        os175_notice(&os,NULL,t);
        reply_id=armed_id=0;
        link175_reply(0,"");
        if(phone.page==PHONE_NOTICE) phone=(phone175_t){0};
        return;
    }
    if((int32_t)(t-d->received)>5000) { armed_id=0; return; }
    if(d->type=='W' || d->type=='w') {
        cached_sky=d->sky;
        sky_expiry=time(NULL)+SKY175_TTL/1000;
        if(d->type=='w') return;
    }
    if(d->type=='L') { os175_line(&os,b[1],d->text+2,18); return; }
    if(d->type=='R') {
        armed_id=wire02_read(b+1);
        armed_at=t;
        return;
    }
    uint32_t id=armed_id;
    armed_id=0;
    if(busy || mood!=READY || card.kind || training || pose || approval.what ||
         os.page==OS_RING || pairing()) return;
    switch(d->type) {
        case 'N':
            if(quiet_now()) break;
            os175_notice(&os,d->text,t);
            reply_id=t-armed_at<5000?id:0;
            os.can_reply=reply_id!=0;
            if(os.page==OS_HOME) {
                phone=(phone175_t){.page=PHONE_NOTICE,.since=t};
                memcpy(phone.notice,d->text,sizeof d->text);
            }
            break;
        case 'W':
            phone=(phone175_t){.page=PHONE_SKY,.sky=d->sky,.since=t};
            break;
        case 'T': {
            uint32_t new_time=wire02_read(b+1);
            struct timeval tv={.tv_sec=new_time};
            uint32_t old=(uint32_t)time(NULL);
            if(!settimeofday(&tv,NULL)) {
                sync_clock(old,new_time,t);
                if(os.saved.local_q!=(int8_t)b[5]) {
                    os.saved.local_q=(int8_t)b[5];
                    handle_action(OS_SAVE,true);
                }
            }
            break;
        }
        case 'H':
            if(options.proactive && !quiet_now() && !private_now() && !phone.page &&
               os.page==OS_HOME && usb_present()) show_card(CARD_WASH);
            break;
        case 'K':
            pending=*d;
            ask_confirmation(CONFIRM_PACK);
            break;
        case 'S':case 'F':
            pending=*d;
            ask_confirmation(d->type=='S'?CONFIRM_OPTIONS:CONFIRM_NETWORK);
            break;
        case 'A': {
            uint32_t v=wire02_read(b+2);
            if(b[1]==10) {
                finish(); pose=v; pose_since=t;
            } else if(b[1]==11) {
                pending=*d; ask_confirmation(CONFIRM_NETWORK);
            } else if(b[1]==12) {
                bool ok=listen02_correct(&detector,b,t);
                show_card(ok?CARD_DONE:CARD_CANCEL);
            } else if(b[1]==6 || b[1]==8) {
                pending=*d;
                ask_confirmation(b[1]==6?CONFIRM_LEARN:CONFIRM_PANEL);
            } else {
                phone=(phone175_t){0};
                handle_action(os175_action(&os,b[1],v,t),true);
            }
            break;
        }
        case 'B': notify_event(b[1]); break;
        case 'G':
            if(os.page==OS_HOME && !private_now()) {
                sequence_size=b[1]; sequence_pos=0;
                sequence_at=t;
                memcpy(sequence,b+2,8);
                react((enum pelusa_gesture)(sequence[0]-1),FX_NONE);
            }
            break;
        default: break;
    }
}
static void sync_phone(uint32_t t,bool usb,bool busy) {
    enum link175 link=link175_state();
    bool hidden=motion.down || motion.muted;
    if(link!=LINK_OFF && (!usb || hidden || link==LINK_LOST ||
       (link!=LINK_READY && (!pairing() || t-pairing_started>=90000)))) {
        dismiss_link();
        if(pairing() || phone.page==PHONE_NOTICE || phone.page==PHONE_OK)
            phone=(phone175_t){.page=hidden || !usb?PHONE_NONE:PHONE_FAILED,.since=t};
        link=LINK_OFF;
    } else if(link==LINK_CHECK && phone.page==PHONE_PAIR) {
        phone=(phone175_t){.page=PHONE_CHECK,.number=link175_digits(),.since=t};
    } else if(link==LINK_READY && pairing()) {
        phone=(phone175_t){.page=PHONE_OK,.since=t};
    }
    os.linked=link==LINK_READY;
    if(os.linked && usb && !hidden) {
        delivery175_t d;
        for(int i=0;i<4 && link175_take(&d);i++) {
            incoming(&d,t,busy);
            memset(&d,0,sizeof d);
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
        if(link175_state()!=LINK_OFF) { dismiss_link(); return; }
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
            record_report();
            dismiss_link();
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
    } else if(event==BTN175_SUMMARY) {
        if(usb && options.personal && link175_state()==LINK_READY) ask_confirmation(CONFIRM_DAY);
        else show_card(options.personal?CARD_PAIR_FIRST:CARD_DISABLED);
    } else if(event==BTN175_TALK) {
        if(mood==READY && !training && options.personal && usb && !private_now() &&
                link175_state()==LINK_READY) ask_confirmation(CONFIRM_ACCESS);
        else control(TAP);
    }
}

static void reflect_prefs(void) {
    options.bright=prefs.brightness;
    options.volume=prefs.volume;
    options.lift=prefs.lift;
    options.gestures=prefs.gestures;
    options.desk=os.saved.desk;
    options.face=os.saved.face;
    options.second_q=os.saved.second_q;
    os.brightness=prefs.brightness;
    os.volume=prefs.volume;
}
static void init_os(void) {
    os175_saved_t saved={0};
    size_t n=sizeof saved;
    if(nvs_get_blob(nv,"desk_v2",&saved,&n)!=ESP_OK || n!=sizeof saved)
        saved=(os175_saved_t){0};
    os175_load(&os,saved,deadlines);
    n=sizeof options;
    if(nvs_get_blob(nv,"v2_settings",&options,&n)!=ESP_OK || n!=sizeof options ||
            !wire02_settings(options)) options=(options02_t){.tag='S',.conversation=1};
    n=sizeof pack;
    if(nvs_get_blob(nv,"profile03",pack,&n)!=ESP_OK || n!=sizeof pack || pack[0]!='K' ||
            !wire02_command(pack)) { memset(pack,0,sizeof pack); pack[0]='K'; }
    life.warmth=remembered;
    life.day=last_birthday;
    reflect_prefs(); /* Web settings can be newer than the Android snapshot. */
    os.epoch=(uint32_t)time(NULL);
    os.diag.reset=esp_reset_reason();
    os.diag.wake=esp_sleep_get_wakeup_cause();
    uint32_t size=0;
    if(esp_flash_get_size(NULL,&size)==ESP_OK) os.diag.flash_kb=size/1024;
}
static bool store_desk(void) {
    return nvs_set_blob(nv,"desk_v2",&os.saved,sizeof os.saved)==ESP_OK && nvs_commit(nv)==ESP_OK;
}
static void apply_prefs(prefs175_t p) {
    if(audio_on) close_audio();
    prefs=p;
    audio175_set_volume(prefs.volume);
    lift175_enable(prefs.lift);
    reflect_prefs();
}
static void accept_change(enum confirm175 what) {
    delivery175_t request=pending;
    pending=(delivery175_t){0};
    if(link175_state()!=LINK_READY || !usb_present() || motion.down || motion.muted) {
        show_card(CARD_CANCEL);
        return;
    }
    if(what==CONFIRM_PACK && request.type=='K' && wire02_command((const uint8_t *)request.text)) {
        if(!request.text[11]) {
            esp_err_t e=nvs_erase_key(nv,"pitch03");
            if(e!=ESP_OK && e!=ESP_ERR_NVS_NOT_FOUND) { show_card(CARD_STORAGE); return; }
            pitch=(pitch03_t){0};
        }
        if(nvs_set_blob(nv,"profile03",request.text,sizeof pack)!=ESP_OK || nvs_commit(nv)!=ESP_OK) {
            show_card(CARD_STORAGE); return;
        }
        memcpy(pack,request.text,sizeof pack);
        show_card(pack[11] && !pitch03_ready(&pitch)?CARD_RETRAIN:CARD_DONE);
    } else if(what==CONFIRM_NETWORK) {
        esp_err_t err=ESP_ERR_INVALID_ARG;
        if(request.type=='F' && wire02_wifi((const uint8_t *)request.text))
            err=settings175_override(nv,(const uint8_t *)request.text);
        else if(request.type=='A' && request.text[1]==11) {
            err=nvs_erase_key(nv,"wifi_v2");
            if(err==ESP_ERR_NVS_NOT_FOUND) err=ESP_OK;
        }
        memset(&request,0,sizeof request);
        if(err==ESP_OK && nvs_commit(nv)==ESP_OK) { dismiss_link(); esp_restart(); }
        show_card(CARD_STORAGE);
    } else if(what==CONFIRM_OPTIONS && request.type=='S') {
        options02_t next;
        memcpy(&next,request.text,sizeof next);
        prefs175_t p={next.bright,next.volume,next.lift,next.gestures};
        if(!wire02_settings(next) || !prefs175_save(nv,p)) { show_card(CARD_STORAGE); return; }
        apply_prefs(p);
        os.saved.desk=next.desk;
        os.saved.face=next.face;
        os.saved.second_q=next.second_q;
        reflect_prefs();
        if(!store_desk() || nvs_set_blob(nv,"v2_settings",&next,sizeof next)!=ESP_OK ||
            nvs_commit(nv)!=ESP_OK) { show_card(CARD_STORAGE); return; }
        if(next.sensitivity!=options.sensitivity) detector=(listen02_t){0};
        options=next;
        show_card(CARD_DONE);
    } else if(what==CONFIRM_PANEL) button(BTN175_PANEL,true);
    else if(what==CONFIRM_LEARN) handle_action(OS_TRAIN,true);
    else if(what==CONFIRM_DAY) daily_summary();
    else if(what==CONFIRM_ACCESS && !private_now() && options.personal && online) {
        personal_turn=true;
        prompt(LISTENING);
    } else show_card(CARD_DISABLED);
}
static void handle_action(enum os_action175 a,bool usb) {
    switch(a) {
        case OS_NONE:case OS_TASK: break;
        case OS_TALK: control(TAP); break;
        case OS_PETTED:
            if(life.warmth<8) life.warmth++;
            react(PELUSA_ABRAZO,FX_PET);
            break;
        case OS_WEATHER: open_sky(usb); break;
        case OS_PREFS: {
            prefs175_t next=prefs;
            next.brightness=os.brightness;
            next.volume=os.volume;
            if(prefs175_save(nv,next)) apply_prefs(next);
            else { reflect_prefs(); show_card(CARD_STORAGE); }
            break;
        }
        case OS_SAVE:
            reflect_prefs();
            if(!store_desk()) show_card(CARD_STORAGE);
            break;
        case OS_MUTE: manual_privacy(); break;
        case OS_LINK: button(BTN175_PHONE,usb); break;
        case OS_WIFI: button(BTN175_PANEL,usb); break;
        case OS_SUMMARY: button(BTN175_SUMMARY,usb); break;
        case OS_PLAY:case OS_PREV:case OS_NEXT:case OS_FIND:
            if(!usb || !os.linked) show_card(CARD_PAIR_FIRST);
            else link175_event(a==OS_PLAY?1:a==OS_PREV?2:a==OS_NEXT?3:4);
            break;
        case OS_TRAIN:
            if(!usb || !usb_present()) show_card(CARD_USB);
            else if(private_now()) show_card(CARD_MIC_OFF);
            else control(ENROLL);
            break;
        case OS_TONE:
            if(motion.down || motion.muted || !prefs.volume) break;
            close_audio();
            publish();
            if(audio175_speaker_only()==ESP_OK) {
                audio_on=true;
                if(os.page==OS_DIAG) (void)audio175_test_tones();
                else for(int i=0;i<3 && codol_audio_beep()==ESP_OK;i++) vTaskDelay(pdMS_TO_TICKS(80));
                close_audio();
            } else (void)audio175_sleep();
            break;
        case OS_REPLY:case OS_DICTATE:
            if(!usb || !os.linked) show_card(CARD_PAIR_FIRST);
            else if(private_now()) show_card(CARD_MIC_OFF);
            else if(!online || (a==OS_REPLY && (!os.can_reply || !reply_id))) show_card(CARD_DISABLED);
            else {
                dictate=a==OS_REPLY?2:1;
                dictation_id=a==OS_REPLY?reply_id:0;
                prompt(LISTENING);
            }
            break;
    }
}
static void die_temperature(void) {
    temperature_sensor_handle_t h=NULL;
    temperature_sensor_config_t cfg=TEMPERATURE_SENSOR_CONFIG_DEFAULT(10,80);
    os.diag.temp_valid=false;
    if(temperature_sensor_install(&cfg,&h)!=ESP_OK) return;
    if(temperature_sensor_enable(h)==ESP_OK) {
        float c=0;
        if(temperature_sensor_get_celsius(h,&c)==ESP_OK) {
            os.diag.temp10=(int16_t)(c*10);
            os.diag.temp_valid=true;
        }
        (void)temperature_sensor_disable(h);
    }
    (void)temperature_sensor_uninstall(h);
}
static unsigned percent(unsigned raw) { return raw>=3200?100:raw/32; }
static void diagnostics(void) {
    os175_diag_t *d=&os.diag;
    d->uptime_sec=now()/1000;
    d->heap_kb=heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)/1024;
    d->psram_kb=heap_caps_get_free_size(MALLOC_CAP_SPIRAM)/1024;
    d->latency_ms=voice_latency_ms();
    d->frames=atomic_load(&total_frames);
    d->fps10=atomic_load(&fps10);
    d->noise=percent(ambient_floor);
    d->energy=vad.energy;
    d->score=detector.score;
    d->hits=detector.hits;
    d->attempts=detector.hits+detector.misses;
    d->imu=motion.started;
    d->tilt_x=motion.tilt_x;
    d->tilt_y=motion.tilt_y;
    unsigned a=0,b=0;
    audio175_levels(&a,&b);
    d->mic_a=percent(a);
    d->mic_b=percent(b);
}
static void record_report(void) {
    os.battery=power175_battery(&os.charging);
    diagnostics();
    die_temperature();
    report02_capture(&os,probes,screen_wakes,sleep_seconds,active_seconds+(now()-active_at)/1000);
}
static void feedback(void) {
    uint8_t d[20]={'D',2,0,(uint8_t)(os.battery<0?255:os.battery),
        (os.charging?1:0)|(os.muted?2:0)|(prefs.lift?4:0)|(prefs.gestures?8:0)|
        (online?16:0)|(options.conversation?32:0),prefs.brightness,prefs.volume,
        os.saved.desk,os.saved.face};
    wire02_u16(d+9,detector.hits);
    wire02_u16(d+11,detector.misses);
    d[13]=detector.score;
    d[14]=vad.energy;
    d[15]=os.diag.fps10<2550?os.diag.fps10/10:255;
    wire02_u16(d+16,voice_latency_ms());
    wire02_u16(d+18,probes);
    link175_publish(d,options);
}
static void service(uint32_t t,bool usb,bool busy) {
    static uint32_t stats_at,pmu_at,temp_at,idle_at,last_tick;

    static bool gyro,initial;
    os.usb=usb;
    os.online=online;
    os.muted=private_now();
    if(!initial || !usb || busy || mood!=READY || vad.active || os.page!=OS_HOME || phone.page || card.kind)
        idle_at=t;
    int target=prefs.brightness;
    if(usb && t-idle_at>=30000) {
        bool night=os.epoch>=1704067200u && (hour_here()>=22 || hour_here()<6);
        if(os.saved.desk==5 || quiet_now() || night) target=5;
        else if(target>25) target=25;
    }
    atomic_store(&requested_light,(unsigned)target);
    if(!initial || t-last_tick>=500) {
        last_tick=t;
        uint32_t epoch=(uint32_t)time(NULL);
        uint32_t expected=os.epoch+(t-clock_mark)/1000;
        if(initial && (epoch>expected+1 || expected>epoch+1)) sync_clock(expected,epoch,t);
        else { os.epoch=epoch; clock_mark=t; }
        os.sky_valid=os.epoch<sky_expiry && sky_expiry-os.epoch<=SKY175_TTL/1000;
        if(os.sky_valid) os.sky=cached_sky;
    }
    bool check=(os.page==OS_DIAG || os.page==OS_POWER || (usb && (os.linked || os.saved.desk==4)));
    if(check && (!pmu_at || t-pmu_at>=15000)) {
        os.battery=power175_battery(&os.charging);
        pmu_at=t;
    }
    bool test=usb && os.page==OS_DIAG;
    if(test && os.slide==0 && (!temp_at || t-temp_at>=5000)) { die_temperature(); temp_at=t; }
    if(test && os.slide==2) {
        if(!gyro && !busy) {
            close_audio();
            os.diag.gyro_valid=qmi175_gyro_test(&os.diag.gyro_x,&os.diag.gyro_y,&os.diag.gyro_z)==ESP_OK;
            gyro=true;
        }
    } else gyro=false;
    if(!initial || ((test || os.linked) && t-stats_at>=200)) {
        diagnostics();
        if(usb) feedback();
        stats_at=t;
    }
    initial=true;
    if(busy || mood!=READY || approval.what || card.kind || pairing() || training || pose || vad.active) return;
    if(os175_tick(&os,t,os.epoch)==OS_TONE) {
        phone=(phone175_t){0};
        reaction=PELUSA_GESTURES;
        preview=false;
        handle_action(OS_TONE,usb);
        return;
    }
    if(!usb || private_now() || phone.page || os.page!=OS_HOME) return;
    if(sequence_size) {
        if(t-sequence_at>=REACTION_MS) {
            sequence_at=t;
            if(++sequence_pos<sequence_size) react((enum pelusa_gesture)(sequence[sequence_pos]-1),FX_NONE);
            else sequence_size=0;
        }
    } else if(!os.saved.desk && prefs.gestures && reaction==PELUSA_GESTURES && !quiet_now()) {
        enum pelusa_gesture g=life02_idle(&life,t,os.epoch,os.saved.local_q,&options,
                                        os.sky_valid?&os.sky:NULL,vad.energy>72);
        if(g!=PELUSA_GESTURES) react(g,life.effect);
    }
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
    os175_touch_reset(&pointer,now());
    controls175_t controls={.ignore=mode==ASK_NOW,.last_active=now()};
    size_t filled=0;
    for(;;) {
        uint32_t events=lift175_sample(&motion);
        if(!prefs.gestures) events&=MOTION_MUTE|MOTION_UNMUTE;
        uint32_t t=now();
        if(t-checked>=180) {
            bool before=usb;
            usb=usb_present();
            checked=t;
            if(before && !usb && mood==READY) {
                filled=0;
                close_audio();
                stop_session();
            }
            if(usb) preview=false;
            else if(os.page!=OS_HOME && os.since && t-os.since>=8000) os175_home(&os);
        }
        if(angry && t-angry_since>=2000) angry=false;
        /* A touch begun in the gallery must never turn into enrollment
         * because its six-second preview expired before finger-up. */
        if(pose && !controls.held && t-pose_since>=6000) pose=0;
        enum button175_event side=keypad175_next();
        bool busy=keypad175_busy();
        if(side==BTN175_OFF) shutdown_board();
        bool touch=false;
        int px=0,py=0;
        bool touch_ok=panel175_point(&touch,&px,&py)==ESP_OK;
        os.diag.touch=touch_ok && touch;
        if(touch_ok && touch) { os.diag.x=px; os.diag.y=py; }
        if(wait_release || !touch_ok) {
            controls=(controls175_t){.ignore=true,.last_active=t};
            os175_touch_reset(&pointer,t);
            wait_release=false;
        }
        if(touch || busy || side!=BTN175_NONE || !usb || private_now()) sequence_size=0;
        if(reaction!=PELUSA_GESTURES && (t-reaction_at>=REACTION_MS || !usb || private_now() ||
           touch || busy || side!=BTN175_NONE || (events&MOTION_SHAKE))) {
            reaction=PELUSA_GESTURES;
            publish();
        }

        if(controls.held && !touch) usb=usb_present();
        bool had_page=phone.page!=PHONE_NONE;
        sync_phone(t,usb,busy || touch || controls.held || pointer.held || pointer.pending || side!=BTN175_NONE || vad.active);
        t=now();
        if(follow.active && !follow02_wait(&follow,t,usb,private_now() || touch || busy || side!=BTN175_NONE,vad.active)) {
            filled=0;
            close_audio();
            finish();
            if(touch) wait_release=true;
            if(side==BTN175_NONE) continue;
            if(side==BTN175_TALK) { wait_release=true; continue; }
        }
        if((personal_turn || dictate) && (!usb || !os.linked)) {
            filled=0;
            close_audio();
            finish();
            continue;
        }
        if(had_page && !phone.page && (touch || controls.held))
            controls=(controls175_t){.ignore=true,.last_active=t};
        if(approval.what!=CONFIRM_NONE) {
            os175_touch_reset(&pointer,t);
            filled=0;
            enum confirm175 what=approval.what;
            bool cancel=!touch_ok || touch || !usb || motion.down || motion.muted || power175_pwr_down();
            if((what>=CONFIRM_PACK || (what==CONFIRM_DEVICE && sensitive)) && !os.linked) cancel=true;
            if(what==CONFIRM_DEVICE && private_now()) cancel=true;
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
            os175_touch_reset(&pointer,t);
            if(dictate || personal_turn) { finish(); }
            else stop_session();
            os175_home(&os);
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
                if(was_pairing) dismiss_link();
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
            os175_touch_reset(&pointer,t);
            (void)os175_tick(&os,t,(uint32_t)time(NULL));
            os175_home(&os);
            if(motion.muted && !usb) standby();
            controls=(controls175_t){.ignore=true,.last_active=t};
            publish();
            vTaskDelay(pdMS_TO_TICKS(8));
            continue;
        }
        if(!usb && (events&MOTION_TABLE) && os.page==OS_HOME) standby();
        if(preview && !phone.page && t-preview_since>=8000) preview=false;
        if(card.kind && t-card_since>=((card.kind==CARD_DAY || card.kind==CARD_RESULT || card.kind==CARD_WASH)?8000u:2500u)) change(READY);
        service(t,usb,busy || touch || pointer.held || pointer.pending || controls.held);
        bool desktop=mood==READY && !training && !pose && !card.kind && !phone.page && !controls.held;
        enum key175 key=NO_KEY;
        if(desktop) {
            (void)controls175_feed(&controls,t,false,usb);
            pointer.immediate=os.page==OS_CALC || os.page==OS_ALARM || os.page==OS_CONTROL;
            enum os_gesture175 g=os175_touch(&pointer,touch,px,py,t);
            if(g!=OS_NO_GESTURE || touch || pointer.pending) {
                filled=0;
                vad_reset(&vad);
                if(g==OS_CLEAR && os.page==OS_HOME && usb && usb_present()) control(CLEAR_PROFILE);
                else if(g!=OS_NO_GESTURE) {
                    enum os_action175 a=os175_input(&os,g,pointer.x,pointer.y,t);
                    handle_action(a,usb);
                }
                publish();
                vTaskDelay(pdMS_TO_TICKS(8));
                continue;
            }
        } else {
            os175_touch_reset(&pointer,t);
            key=controls175_feed(&controls,t,touch,usb);
        }
        if(key==HOLDING) { filled=0; vad_reset(&vad); vTaskDelay(pdMS_TO_TICKS(8)); continue; }
        if(key!=NO_KEY && phone.page) {
            filled=0;
            if(pairing()) dismiss_link();
            if(phone.page==PHONE_NOTICE && key==TAP) {
                os.page=OS_INBOX;
                os.since=t;
                os.slide=0;
            }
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
        if(key!=NO_KEY) {
            filled=0;
            /* Long presses during a turn cancel that turn. Only the USB
             * home screen or gallery can start profile management. */
            if(mood!=READY || card.kind || training) {
                close_audio();
                finish();
            } else control(key);
            continue;
        }
        if(pairing() || (!usb && (phone.page || os.page!=OS_HOME))) {
            filled=0;
            if(audio_on) close_audio();
            publish();
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }
        enum action175 act=(preview || card.kind || follow.active)?KEEP:mode175_tick(mood,usb,vad.active,training,t-since);
        if(act==STANDBY) standby();
        if(act==END_TURN) { filled=0; finish(); continue; }
        if(act==RETRY_TAKE) { filled=0; prompt(LEARNING); continue; }
        if(manual_mute || card.kind) {
            filled=0;
            publish();
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        if(mood==READY && os.page==OS_HOME && !controls.ignore && !phone.page) {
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
            filled=0;
            if(audio_on) close_audio();
            vTaskDelay(pdMS_TO_TICKS(8));
            continue;
        }
        open_audio();
        /* One 10 ms DMA block per IMU sample, two per 20 ms VAD frame. */
        esp_err_t err=codol_audio_read(block+filled,FRAME/2);
        if(err==ESP_ERR_INVALID_RESPONSE) {
            filled=0;
            vad_reset(&vad);
            if(mood==LISTENING||mood==LEARNING) {
                stop_session();
                change(FAILURE);
            }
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
        if(usb && mood==READY && !vad.active && !n)
            ambient_floor=vad.noise<16?16:vad.noise>320?320:vad.noise;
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
            if(usb && hint!=PELUSA_GESTURES) react(hint,FX_NONE);
        }
    }
}

void app_main(void) {
    ESP_ERROR_CHECK(power175_init());
    bool usb=usb_present();
    bool maintenance=portal175_requested() && usb;
    bool resumed=esp_reset_reason()==ESP_RST_DEEPSLEEP;
    uint32_t epoch=(uint32_t)time(NULL);
    if(resumed && epoch>=last_sleep && epoch-last_sleep<86400) sleep_seconds+=epoch-last_sleep;
    bool due=resumed && os175_due(&suspended,&deadlines,epoch);
    bool trial=esp_reset_reason()!=ESP_RST_DEEPSLEEP && ota175_trial();
    bool from_power=power175_woke_pwr(), from_boot=power175_woke_boot();
    bool side=from_power || from_boot;
    if(side && !maintenance) keypad175_start(from_power && esp_reset_reason()==ESP_RST_DEEPSLEEP,from_boot);
    enum boot175 mode=lift175_boot(&motion,usb,!due && esp_sleep_get_wakeup_cause()==ESP_SLEEP_WAKEUP_TIMER,
                                  power175_woke_touch() || side || due,!due && power175_woke_motion());
    if(due) mode=usb?DESK:PREVIEW;
    if(side) mode=usb?DESK:PREVIEW; /* A key never implies an open microphone. */
    if(mode==PROBE_SLEEP) { probes++; sleep_or_restart(); }
    active_at=now();
    if(mode!=COLD_SLEEP) screen_wakes++;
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
    init_os();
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
    ESP_ERROR_CHECK(xTaskCreatePinnedToCore(animate,"pelusa",10240,NULL,3,NULL,1)==pdPASS?ESP_OK:ESP_ERR_NO_MEM);
    run(usb_present(),mode);
}
