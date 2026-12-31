/* Hardware adapter for the Android virtual 1.75C. No emulated GPIO register
 * reads, radio, timers or synthetic microphone results. Kotlin supplies time,
 * acceleration, contacts and real mono PCM. All JNI calls run on the UI thread.
 * Like the S3, the renderer and detector own a single set of static buffers. */
#include <jni.h>
#include <string.h>
#include "face.h"
#include "kws.h"
#include "vad.h"
#include "viseme.h"
#include "buttons175.h"
#include "os175.h"
#include "motion175.h"
#include "gravity175.h"
#include "gallery175.h"
#include "scale175.h"
#include "life02.h"
#include "listen02.h"
#include "wake175.h"
#include "coat03.h"
#include "pitch03.h"

#define METHOD(name) JNICALL Java_xyz_bauber_codol_SimNative_##name
#define ARGS JNIEnv *env, jobject self
#define IGNORE (void)env; (void)self
enum { CAP=16000*8, TILES=SIDE175*SIDE175 };
enum { CLEAR=40, GLANCE, OFF, GALLERY, FLIP, LIFT, AWAY, ACCIDENT,
       HIT=50, MISS, AUDIO, TRAIN_MORE, TRAIN_DONE, TRAIN_BAD, UNDER, CONTACT, SHAKE, FLIP_UP };
_Static_assert(OS_TALK==1 && OS_MUTE==5 && OS_SUMMARY==10 && OS_TRAIN==15 &&
               OS_REPLY==18 && GALLERY175==30 && FRAME==320,"Update SimNative.kt");

static struct {
    uint16_t canvas[480*480],scratch[240*240],map[SIDE175],out[TILES];
    os175_t os;
    os175_touch_t pointer;
    os175_cache_t cache;
    buttons175_t buttons;
    motion175_t motion;
    life02_t life;
    options02_t prefs;
    listen02_t detector;
    phone175_t phone;
    uint32_t fur,accent,kind,posed,frames_at,frames,active_at;
    unsigned pose,ambient,idle_pose;
    uint32_t idle_since,sky_at;
    pitch03_t pitch;
    bool prefer_pitch,rejected_pitch;
    bool mute,hidden;
    enum effect02 effect;
    vad_t vad;
    int16_t pcm[CAP];
    size_t n;
} s;

static void clear_utterance(void) {
    memset(s.pcm,0,sizeof s.pcm);
    s.n=0;
    vad_reset(&s.vad);
    s.vad.noise=s.ambient;
}
static void reset_input(void) {
    s.buttons=(buttons175_t){0};
    s.pointer=(os175_touch_t){0};
    s.os.diag.touch=false;
    clear_utterance();
}
JNIEXPORT jboolean METHOD(init)(ARGS,jbyteArray prefs,jint zone,jint now,jint epoch,jint kind,jint fur,jint accent) {
    (void)self;
    memset(&s,0,sizeof s);
    codol_kws_clear();
    if(!prefs || (*env)->GetArrayLength(env,prefs)!=20 || zone< -48 || zone>56) return JNI_FALSE;
    (*env)->GetByteArrayRegion(env,prefs,0,20,(jbyte *)&s.prefs);
    if(!wire02_settings(s.prefs)) return JNI_FALSE;
    os175_saved_t saved={.desk=s.prefs.desk,.face=s.prefs.face,.local_q=zone,.second_q=s.prefs.second_q};
    os175_load(&s.os,saved,(os175_timers_t){0});
    s.os.epoch=epoch; s.os.usb=true;
    s.os.volume=s.prefs.volume; s.os.brightness=s.prefs.bright;
    s.os.battery=85; /* selectable simulated gauge */
    s.os.charging=true;
    s.active_at=s.frames_at=now;
    s.fur=fur; s.accent=accent; s.kind=kind;
    s.ambient=80;
    scale175_map(s.map);
    motion175_reset(&s.motion,false);
    codol_kws_sensitivity(s.prefs.sensitivity==1?CODOL_STRICT:
        s.prefs.sensitivity==2?CODOL_SENSITIVE:CODOL_AUTO);
    reset_input();
    return JNI_TRUE;
}

static void home(void) {
    os175_home(&s.os);
    s.phone=(phone175_t){0};
    s.pose=s.idle_pose=0;
    s.cache.valid=false;
    reset_input();
}
static void show(unsigned n,uint32_t now,enum effect02 effect) {
    s.idle_pose=0;
    s.pose=n<=GALLERY175?n:0;
    s.posed=now; s.effect=effect;
}
static int action(enum os_action175 a,uint32_t t) {
    switch(a) {
        case OS_MUTE: s.mute=!s.mute; s.os.muted=s.mute || s.hidden; home(); break;
        case OS_PETTED:
            if(s.life.warmth<8) s.life.warmth++;
            show(PELUSA_ABRAZO+1,t,FX_PET);
            break;
        case OS_WEATHER: home(); companion175_demo(&s.phone,0,t); break;
        default: break;
    }
    return (int)a;
}
static int touch(bool pressed,int x,int y,uint32_t t) {
    if(pressed) s.idle_pose=0;
    s.os.diag.touch=pressed;
    if(pressed) { s.os.diag.x=x; s.os.diag.y=y; }
    s.pointer.immediate=s.os.page==OS_CALC || s.os.page==OS_ALARM || s.os.page==OS_CONTROL;
    enum os_gesture175 g=os175_touch(&s.pointer,pressed,x,y,t);
    if(g==OS_NO_GESTURE) return 0;
    if(s.phone.page) {
        if(s.phone.page==PHONE_NOTICE) {
            home();
            if(g==OS_TAP) { s.os.page=OS_INBOX; s.os.since=t; s.os.slide=0; }
            return 0;
        }
        if(g==OS_TAP) {
            companion175_demo(&s.phone,s.phone.page==PHONE_DEMO?s.phone.number+1:0,t);
            return OS_WEATHER;
        }
        home();
        return 0;
    }
    if(s.pose && s.effect==FX_NONE && g==OS_TAP) { home(); return GLANCE; }
    s.pose=0;
    if(g==OS_CLEAR && s.os.page==OS_HOME) return CLEAR;
    return action(os175_input(&s.os,g,s.pointer.x,s.pointer.y,t),t);
}
static int buttons(bool pwr,bool boot,uint32_t t) {
    if(pwr || boot) s.idle_pose=0;
    switch(buttons175_feed(&s.buttons,t,pwr,boot)) {
        case BTN175_WAKE:home(); return GLANCE;
        case BTN175_MUTE:return action(OS_MUTE,t);
        case BTN175_OFF:home(); return OFF;
        case BTN175_TALK:return OS_TALK;
        case BTN175_SUMMARY:return OS_SUMMARY;
        case BTN175_PANEL:return OS_WIFI;
        case BTN175_PHONE:return OS_LINK;
        case BTN175_GALLERY: {
            unsigned next=s.pose%GALLERY175+1;
            home(); show(next,t,FX_NONE);
            return GALLERY;
        }
        case BTN175_SKY:return action(OS_WEATHER,t);
        default: return 0;
    }
}
static int movement(int x,int y,int z,uint32_t t) {
    if(x < -8000 || y < -8000 || z < -8000 || x>8000 || y>8000 || z>8000) return 0;
    uint32_t ev=motion175_feed(&s.motion,t,x,y,z);
    s.os.diag.imu=s.motion.started;
    s.os.diag.tilt_x=s.motion.tilt_x; s.os.diag.tilt_y=s.motion.tilt_y;
    bool hidden=s.motion.down || s.motion.muted;
    s.os.muted=hidden || s.mute;
    if(hidden!=s.hidden) {
        s.hidden=hidden;
        home();
        return hidden?FLIP:FLIP_UP;
    }
    if(hidden) return 0;
    if((ev&MOTION_LIFT) && s.prefs.lift) return LIFT;
    if(ev&MOTION_TABLE) return AWAY;
    if(!s.prefs.gestures || s.os.page!=OS_HOME || s.phone.page) return 0;
    if(ev&MOTION_SHAKE) { show(PELUSA_ENFADARSE+1,t,FX_DIZZY); return SHAKE; }
    if(ev&MOTION_DOUBLE) return OS_TALK;
    return 0;
}
/* Short reactions run on the existing USB refresh only. Keep them separate
 * from the gallery: a spontaneous greeting must never block the wake word. */
static void idle_scene(uint32_t t,bool awake) {
    unsigned local_hour=(unsigned)(((int64_t)s.os.epoch+s.os.saved.local_q*900)/3600+24)%24;
    bool quiet=s.prefs.quiet_from!=s.prefs.quiet_to &&
               (s.os.epoch<1704067200u || wire02_is_quiet(s.prefs,local_hour));
    if(!awake || !s.os.usb || s.os.muted || !s.prefs.gestures || quiet ||
       s.os.page!=OS_HOME || s.os.saved.desk || s.phone.page || s.pose ||
       s.vad.active || s.pointer.held || s.pointer.pending || buttons175_busy(&s.buttons)) {
        s.idle_pose=0;
        return;
    }
    if(s.idle_pose && t-s.idle_since<1400u) return;
    enum pelusa_gesture g=life02_idle(&s.life,t,s.os.epoch,s.os.saved.local_q,&s.prefs,
                                     s.os.sky_valid?&s.os.sky:NULL,s.vad.energy>72);
    s.idle_pose=g==PELUSA_GESTURES?0:(unsigned)g+1;
    s.idle_since=t;
}
static int tick(uint32_t t,uint32_t epoch,int readiness) {
    s.os.epoch=epoch;
    if(s.os.sky_valid && t-s.sky_at>=SKY175_TTL) s.os.sky_valid=false;
    if(!readiness) { s.idle_pose=0; return 0; }
    if(s.buttons.pending && !s.buttons.held) {
        int event=buttons(false,false,t);
        if(event) return event;
    }
    if(s.pointer.pending && !s.pointer.held) {
        int event=touch(false,0,0,t);
        if(event) return event;
    }
    if(s.pose && t-s.posed>=(s.effect==FX_NONE?6000u:1500u)) s.pose=0;
    if(s.phone.page && !companion175_visible(&s.phone,t,s.os.usb)) s.phone=(phone175_t){0};
    if(s.pointer.held || s.buttons.held) return 0;
    enum os_action175 a=os175_tick(&s.os,t,epoch);
    if(a==OS_TONE) { s.pose=0; s.phone=(phone175_t){0}; }
    if(s.hidden) { os175_home(&s.os); return 0; }
    idle_scene(t,readiness==1 && a==OS_NONE);
    return action(a,t);
}
JNIEXPORT jint METHOD(input)(ARGS,jint cmd,jint a,jint b,jint c,jint now) {
    IGNORE;
    uint32_t t=(uint32_t)now;
    switch(cmd) {
        case 0:return tick(t,a,b);
        case 1:return touch(a!=0,b,c,t);
        case 2:return buttons(a!=0,b!=0,t);
        case 3:return movement(a,b,c,t);
        case 4:{
            int x,y,z;
            motion175_demo(a,b,&x,&y,&z);
            return movement(x,y,z,t);
        }
        case 5:home(); break;
        case 6:
            home();
            s.os.usb=a!=0; s.os.charging=a!=0; s.os.battery=b<0 || b>100?-1:b;
            if(!a) { s.os.linked=false; os175_forget(&s.os); }
            break;
        case 7:home(); show(a,t,FX_NONE); break;
        case 8:return action(OS_WEATHER,t);
        case 9:return action(OS_MUTE,t);
        case 10:motion175_reset(&s.motion,false); s.hidden=false; s.os.muted=s.mute; break;
        case 11:reset_input(); break;
        case 12:s.os.online=a!=0; s.os.linked=a!=0 && s.os.usb; break;
        case 13:
            s.os.page=OS_DIAG; s.os.since=t; s.os.slide=0; break;
        case 14: {
            uint8_t cmd_data[20]={'A',12,a!=0};
            wire02_u16(cmd_data+6,s.detector.hits);
            wire02_u16(cmd_data+8,s.detector.misses);
            return listen02_correct(&s.detector,cmd_data,t)?1:0;
        }
        case 15: /* End simulator. Drop data owned by static firmware components. */
            codol_kws_clear();
            memset(&s,0,sizeof s);
            break;
        case 16: /* One-shot synthetic motion starts from a level device. */
            motion175_reset(&s.motion,a==DEMO_LIFT);
            break;
        case 17:clear_utterance(); break;
        case 18:if(!codol_kws_count()) s.prefer_pitch=a!=0; break;
        case 19:
            s.life.warmth=a<0?0:a>8?8:a;
            s.life.day=b<0?0:(uint32_t)b;
            break;
        default:break;
    }
    return 0;
}
JNIEXPORT void METHOD(status)(ARGS,jintArray state) {
    (void)self;
    jint result[]={s.os.page,s.os.volume,s.os.brightness,s.os.muted,s.pose,s.detector.score,
        s.detector.hits,s.detector.misses,codol_kws_count(),s.vad.energy,s.vad.active,
        s.hidden,s.os.diag.fps10,s.phone.page,s.detector.bias,s.pointer.held||s.pointer.pending||buttons175_busy(&s.buttons),
        s.prefs.sensitivity,codol_kws_last_reason(),s.os.saved.desk,
        !s.prefer_pitch?0:pitch03_ready(&s.pitch)?2:1,s.rejected_pitch,
        s.life.warmth,s.life.day,s.idle_pose,s.idle_pose?s.life.effect:FX_NONE};
    if(state && (size_t)(*env)->GetArrayLength(env,state)>=sizeof result/sizeof result[0])
        (*env)->SetIntArrayRegion(env,state,0,sizeof result/sizeof result[0],result);
}
/* Use exactly the S3 companion frame parser for weather and offline alerts.
 * Accept a complete weather or notice transfer only. Never accept control writes. */
JNIEXPORT jboolean METHOD(delivery)(ARGS,jbyteArray data,jint now) {
    (void)self;
    if(!data || !s.os.usb || s.hidden) return JNI_FALSE;
    int n=(*env)->GetArrayLength(env,data);
    if(n!=20 && n!=120) return JNI_FALSE;
    uint8_t bytes[120];
    (*env)->GetByteArrayRegion(env,data,0,n,(jbyte *)bytes);
    fragments175_t fragments={0};
    delivery175_t d={0};
    for(int i=0;i<n;i+=20) {
        if(bytes[i]!=(n==20?'W':'N')) return JNI_FALSE;
        int result=companion175_receive(&fragments,&d,bytes+i,20,now);
        if(result!=(i+20==n?1:0)) return JNI_FALSE;
    }
    home();
    if(d.type=='W') {
        s.os.sky=d.sky;
        s.os.sky_valid=true;
        s.sky_at=now;
        s.phone=(phone175_t){.page=PHONE_SKY,.since=now,.sky=d.sky};
    } else {
        s.os.linked=true;
        os175_notice(&s.os,d.text,now);
        s.phone=(phone175_t){.page=PHONE_NOTICE,.since=now};
        memcpy(s.phone.notice,d.text,sizeof d.text);
    }
    return JNI_TRUE;
}
JNIEXPORT void METHOD(note)(ARGS,jbyteArray text,jint now) {
    (void)self;
    if(!text) return;
    int n=(*env)->GetArrayLength(env,text);
    if(n<1 || n>192) return;
    char data[192];
    (*env)->GetByteArrayRegion(env,text,0,n,(jbyte *)data);
    home();
    os175_line(&s.os,OS_LINE_DICTATED,data,n);
    s.os.page=OS_NOTES;
    s.os.since=now;
}
JNIEXPORT jboolean METHOD(profile)(ARGS,jbyteArray data) {
    (void)self;
    codol_kws_clear();
    s.detector=(listen02_t){0};
    clear_utterance();
    s.prefer_pitch=s.rejected_pitch=false;
    s.pitch=(pitch03_t){0};
    if(!data) return JNI_TRUE;
    int n=(*env)->GetArrayLength(env,data);
    if(n<1 || n>CODOL_KWS_MAX_BLOB+8) return JNI_FALSE;
    uint8_t tmp[CODOL_KWS_MAX_BLOB+8];
    (*env)->GetByteArrayRegion(env,data,0,n,(jbyte *)tmp);
    /* Keep an optional local pitch envelope outside the board KWS format. */
    bool extra=n>8 && tmp[0]==0xc0 && tmp[1]==3;
    int start=extra?8:0;
    bool ok=codol_kws_import(tmp+start,n-start) && codol_kws_count()==CODOL_KWS_MAX_TAKES;
    if(!ok) codol_kws_clear();
    if(ok && extra) {
        s.prefer_pitch=true;
        for(int i=0;i<3;i++) s.pitch.hz[i]=(uint16_t)(tmp[2+i*2]|tmp[3+i*2]<<8);
    }
    return ok;
}
JNIEXPORT jbyteArray METHOD(exportProfile)(ARGS) {
    (void)self;
    uint8_t tmp[CODOL_KWS_MAX_BLOB+8]={0xc0,3};
    if(codol_kws_count()!=CODOL_KWS_MAX_TAKES) return NULL;
    int start=s.prefer_pitch?8:0;
    if(start) for(int i=0;i<3;i++) wire02_u16(tmp+2+2*i,s.pitch.hz[i]);
    size_t n=codol_kws_export(tmp+start,CODOL_KWS_MAX_BLOB);
    if(!n || n>CODOL_KWS_MAX_BLOB) return NULL;
    n+=start;
    jbyteArray result=(*env)->NewByteArray(env,n);
    if(result) (*env)->SetByteArrayRegion(env,result,0,n,(jbyte *)tmp);
    return result;
}

JNIEXPORT jint METHOD(sample)(ARGS,jshortArray pcm,jint mode,jint now) {
    (void)self;
    if(!pcm || (*env)->GetArrayLength(env,pcm)!=FRAME || s.os.muted ||
       (mode!=LISTENING && mode!=LEARNING && (mode!=READY || !s.os.usb))) return 0;
    int16_t samples[FRAME];
    (*env)->GetShortArrayRegion(env,pcm,0,FRAME,(jshort *)samples);
    bool question=mode==LISTENING;
    size_t cap=question?CAP:CODOL_KWS_MAX_SAMPLES;
    size_t n=(question?vad_feed:vad_feed_wake)(&s.vad,samples,s.pcm,cap);
    if(!n) {
        if(mode==READY && !s.vad.active) s.ambient=s.vad.noise<16?16:s.vad.noise>320?320:s.vad.noise;
        return 0;
    }
    if(question) {
        if(n<4000) { clear_utterance(); return UNDER; }
        s.n=n;
        return AUDIO;
    }
    if(mode==LEARNING) {
        bool ok=codol_kws_train(s.pcm,n);
        if(ok && s.prefer_pitch) s.pitch.hz[codol_kws_count()-1]=pitch03_estimate(s.pcm,n);
        clear_utterance();
        return !ok?TRAIN_BAD:codol_kws_count()==CODOL_KWS_MAX_TAKES?TRAIN_DONE:TRAIN_MORE;
    }
    float score=0.f;
    bool hit;
    if(codol_kws_count()==CODOL_KWS_MAX_TAKES) {
        hit=codol_kws_match(s.pcm,n,&score);
        /* Same bounded supervised adjustment as the board. */
        int bias=s.detector.bias;
        if(bias>0) hit=hit && score>=codol_kws_threshold()+bias*.01f;
        else if(bias<0 && !hit && codol_kws_last_reason()==CODOL_KWS_MISMATCH &&
                codol_kws_runner_up()>=.68f && score>=.71f &&
                score>=codol_kws_threshold()+bias*.01f) hit=true;
    } else hit=wake175_detect(s.pcm,n,&score,listen02_threshold(&s.detector,s.prefs.sensitivity))!=WAKE_OTHER;
    s.rejected_pitch=hit && s.prefer_pitch && pitch03_ready(&s.pitch) &&
        !pitch03_near(&s.pitch,pitch03_estimate(s.pcm,n));
    if(s.rejected_pitch) hit=false;
    listen02_record(&s.detector,hit,score,now);
    clear_utterance();
    return hit?HIT:MISS;
}
JNIEXPORT jshortArray METHOD(take)(ARGS) {
    (void)self;
    if(!s.n || s.n>CAP) return NULL;
    jshortArray result=(*env)->NewShortArray(env,s.n);
    if(result) (*env)->SetShortArrayRegion(env,result,0,s.n,(jshort *)s.pcm);
    clear_utterance();
    return result;
}
static void play_face(uint32_t elapsed,const int16_t *pcm,size_t n) {
    unsigned level=0;
    for(size_t i=0;i<n;i++) level+=pcm[i]<0?-(int)pcm[i]:pcm[i];
    level=n?level/n/32:0;
    face_draw(s.canvas,SPEAKING,elapsed,level>100?100:level,0);
    face_draw_mouth(s.canvas,n?codol_viseme(pcm,n):0);
}
JNIEXPORT jboolean METHOD(render)(ARGS,jshortArray dest,jint now,jint mode,jint elapsed,
                               jshortArray sound,jint offset,jboolean listening) {
    (void)self;
    if(!dest || (*env)->GetArrayLength(env,dest)!=TILES || mode<REST || mode>=MOODS) return JNI_FALSE;
    uint32_t t=now;
    s.os.diag.uptime_sec=(t-s.active_at)/1000;
    s.os.diag.energy=s.vad.energy;
    s.os.diag.noise=s.ambient/32;
    s.os.diag.score=s.detector.score;
    s.os.diag.attempts=s.detector.hits+s.detector.misses;
    s.os.diag.hits=s.detector.hits;
    bool pelusa=false;
    if(mode==REST) memset(s.canvas,0,sizeof s.canvas);
    else if(mode==READY && s.hidden)
        face_draw_gesture(s.canvas,PELUSA_DORMIR,elapsed);
    else if(mode==READY && s.phone.page)
        companion175_draw(s.canvas,&s.phone,t-s.phone.since);
    else if(mode==READY && s.pose) {
        if(s.effect!=FX_NONE) {
            face_draw_gesture(s.canvas,s.pose-1,t-s.posed);
            life02_draw(s.canvas,s.effect,t-s.posed);
        } else gallery175_draw(s.canvas,s.pose,t-s.posed);
        pelusa=true;
    } else if(mode==READY && s.idle_pose && !s.os.muted) {
        uint32_t age=t-s.idle_since;
        unsigned gesture=s.idle_pose-1;
        face_draw_gesture(s.canvas,gesture,gesture==PELUSA_CUMPLEANOS?age*3/2:age);
        life02_draw(s.canvas,s.life.effect,age);
        pelusa=true;
    } else if(mode==READY && os175_visible(&s.os)) {
        if(!os175_redraw(&s.cache,&s.os,t)) return JNI_FALSE;
        os175_draw(s.canvas,&s.os,t);
    } else {
        pelusa=true;
        if(mode==SPEAKING) {
            int16_t frame[800];
            int len=sound?(*env)->GetArrayLength(env,sound):0;
            int n=offset>=0 && offset<len?len-offset:0;
            if(n>800) n=800;
            if(n) (*env)->GetShortArrayRegion(env,sound,offset,n,(jshort *)frame);
            play_face(elapsed,frame,n);
        } else if(mode==READY && s.os.muted)
            face_draw_gesture(s.canvas,PELUSA_DORMIR,elapsed);
        else {
            face_draw(s.canvas,mode,elapsed,s.vad.energy,codol_kws_count());
            if(mode==READY && s.prefs.gestures)
                gravity175_draw(s.canvas,s.scratch,s.motion.tilt_x,s.motion.tilt_y);
        }
        const char *label=mode==LISTENING?"TE ESCUCHO":mode==LEARNING?"TU FRASE":
            mode==THINKING?"CONSULTA IA":mode==SPEAKING?(s.os.online?"VOZ IA":"ECO LOCAL"):
            s.os.muted?"MICRO APAGADO":listening?(codol_kws_count()==3?"TU FRASE":"HOLA CODOL"):"TOCA PARA HABLAR";
        letters(s.canvas,label,405,3,18,0xcefc);
    }
    if(mode!=READY || s.hidden || s.phone.page || s.pose || pelusa) s.cache.valid=false;
    if(pelusa || (mode==READY && s.hidden)) coat03_draw(s.canvas,s.kind,s.fur,s.accent);
    /* Bitmap RGB_565 has native byte order, unlike the big-endian SPI transfer. */
    for(unsigned y=0;y<SIDE175;y++)
        for(unsigned x=0;x<SIDE175;x++) s.out[y*SIDE175+x]=s.canvas[480*s.map[y]+s.map[x]];
    (*env)->SetShortArrayRegion(env,dest,0,TILES,(jshort *)s.out);
    s.frames++;
    s.os.diag.frames++;
    if(t-s.frames_at>=1000) {
        s.os.diag.fps10=s.frames*10000u/(t-s.frames_at);
        s.frames_at=t;
        s.frames=0;
    }
    return JNI_TRUE;
}
