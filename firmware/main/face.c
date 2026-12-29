#include "face.h"
#include "aurora.h"
#include "letters.h"
#include <string.h>

/* Datos constantes de flash. Se regeneran con host/pack_pelusa.mjs. */
struct pelusa_step { uint16_t frame, ms; };
#include "pelusa/timeline.inc"
#include "pelusa/saludar.inc"
#include "pelusa/preguntar.inc"
#include "pelusa/contestar.inc"
#include "pelusa/dormir.inc"
#include "pelusa/preocuparse.inc"
#include "pelusa/enfadarse.inc"
#include "pelusa/hablar.inc"
#include "pelusa/escuchar.inc"
#include "pelusa/pensar.inc"
#include "pelusa/activar.inc"
#include "pelusa/duda.inc"
#include "pelusa/exito.inc"
#include "pelusa/abrazo.inc"
#include "pelusa/cumpleanos.inc"
#include "pelusa/felicitar.inc"
#include "pelusa/regalo.inc"
#include "pelusa/calendario.inc"
#include "pelusa/correo.inc"
#include "pelusa/buscar.inc"
#include "pelusa/parpadear.inc"
#include "pelusa/respirar.inc"

/* Una secuencia se puede reproducir entera o como introducción y bucle.
 * En el visor la secuencia completa sigue el orden del atlas original. */
typedef struct { const struct pelusa_step *steps; unsigned count; } sequence_t;
typedef struct {
    const uint16_t *const *poses;
    sequence_t full, loop;
    unsigned intro;
} clip_t;
#define SEQ(a) {a,sizeof a/sizeof a[0]}
#define CLIP(n) {pelusa_##n, SEQ(pasos_##n), {NULL,0}, 0}
#define LOOP(n,k) {pelusa_##n, SEQ(pasos_##n), SEQ(bucle_##n), k}
static const clip_t clips[PELUSA_GESTURES]={
    [PELUSA_SALUDAR]=CLIP(saludar),
    [PELUSA_PREGUNTAR]=CLIP(preguntar),
    [PELUSA_CONTESTAR]=CLIP(contestar),
    [PELUSA_DORMIR]=LOOP(dormir,2),
    [PELUSA_PREOCUPARSE]=CLIP(preocuparse),
    [PELUSA_ENFADARSE]=CLIP(enfadarse),
    [PELUSA_HABLAR]=CLIP(hablar),
    [PELUSA_ESCUCHAR]=LOOP(escuchar,2),
    [PELUSA_PENSAR]=LOOP(pensar,1),
    [PELUSA_ACTIVAR]=CLIP(activar),
    [PELUSA_DUDA]=CLIP(duda),
    [PELUSA_EXITO]=CLIP(exito),
    [PELUSA_ABRAZO]=CLIP(abrazo),
    [PELUSA_CUMPLEANOS]=CLIP(cumpleanos),
    [PELUSA_FELICITAR]=CLIP(felicitar),
    [PELUSA_REGALO]=CLIP(regalo),
    [PELUSA_CALENDARIO]=CLIP(calendario),
    [PELUSA_CORREO]=CLIP(correo),
    [PELUSA_BUSCAR]=LOOP(buscar,1),
    [PELUSA_PARPADEAR]=CLIP(parpadear),
    [PELUSA_RESPIRAR]=LOOP(respirar,0)
};
#undef LOOP
#undef CLIP
#undef SEQ

static uint32_t duration(sequence_t seq) {
    uint32_t total=0;
    for(unsigned i=0;i<seq.count;i++) total+=seq.steps[i].ms;
    return total;
}

static unsigned frame_at(sequence_t seq,uint32_t ms) {
    for(unsigned i=0;i+1<seq.count;i++) {
        if(ms<seq.steps[i].ms) return seq.steps[i].frame;
        ms-=seq.steps[i].ms;
    }
    return seq.steps[seq.count-1].frame;
}

static const uint16_t *pose(enum pelusa_gesture gesture,uint32_t ms) {
    const clip_t *c=&clips[gesture];
    if(c->loop.count) {
        uint32_t entry=duration((sequence_t){c->full.steps,c->intro});
        if(ms>=entry) return c->poses[frame_at(c->loop,(ms-entry)%duration(c->loop))];
    }
    return c->poses[frame_at(c->full,ms)];
}

/* Como Reposo.h de Pelusa v2. Usar los pasos completos de respirar (3,2 s).
 * Los dos tramos de bajada son algo más lentos que los de subida. */
static const uint16_t *idle_pose(uint32_t ms) {
    sequence_t breath=clips[PELUSA_RESPIRAR].full;
    uint32_t cycle=duration(breath), blink=duration(clips[PELUSA_PARPADEAR].full);
    uint32_t t=ms%(3*cycle+2*blink);
    bool second=t>=cycle+blink;
    if(second) t-=cycle+blink;
    unsigned awake=second?2*cycle:cycle;
    if(t>=awake) return pose(PELUSA_PARPADEAR,t-awake);
    return pelusa_respirar[frame_at(breath,t%cycle)];
}

static const uint16_t *listening_pose(uint32_t ms) {
    uint32_t intro=duration(clips[PELUSA_ACTIVAR].full);
    return ms<intro?pose(PELUSA_ACTIVAR,ms):pose(PELUSA_ESCUCHAR,ms-intro);
}

/* Cada fila lleva x, longitud y los píxeles visibles. Al cambiar de pose
 * borrar también los márgenes de la fila anterior sin vaciar la pantalla. */
static void body(uint16_t *pixels,const uint16_t *data,int dy) {
    uint16_t *row=pixels+(PELUSA_Y+dy)*480+PELUSA_X;
    for(int y=0;y<PELUSA_SIZE;y++,row+=480) {
        unsigned x=*data++, n=*data++;
        if(x) memset(row,0,x*sizeof *row);
        if(n) memcpy(row+x,data,n*sizeof *row);
        if(x+n<PELUSA_SIZE) memset(row+x+n,0,(PELUSA_SIZE-x-n)*sizeof *row);
        data+=n;
    }
}

void face_draw_mouth(uint16_t *pixels,unsigned viseme) {
    if(!pixels || viseme>=PELUSA_MOUTHS) return;
    uint16_t *row=pixels+PELUSA_MOUTH_Y*480+PELUSA_MOUTH_X;
    const uint16_t *src=pelusa_bocas[viseme];
    for(int y=0;y<PELUSA_MOUTH_H;y++,row+=480,src+=PELUSA_MOUTH_W)
        memcpy(row,src,PELUSA_MOUTH_W*sizeof *src);
}

/* El medidor de reproducción da 0..100 con suavizado, no fonemas. */
static unsigned opening(unsigned level) {
    return level<8?0:level<32?1:level<62?2:3;
}

void face_draw_halo(uint16_t *pixels,enum codol_mood s,uint32_t ms,unsigned energy) {
    if(!pixels || (unsigned)s>=MOODS) return;
    bool voice=s==LISTENING || s==SPEAKING || s==LEARNING;
    aurora_render(pixels,ms,voice?energy:0,s==SPEAKING || s==FAILURE);
}

enum face_damage face_update_voice(uint16_t *pixels,enum codol_mood s,
                                   uint32_t ms,unsigned level,uint32_t prev_ms,unsigned prev_level) {
    face_draw_halo(pixels,s,ms,level);
    if(s==SPEAKING && opening(level)!=opening(prev_level)) {
        face_draw_mouth(pixels,opening(level));
        return FACE_MOUTH;
    }
    if(s==LISTENING) {
        const uint16_t *next=listening_pose(ms);
        if(next!=listening_pose(prev_ms)) {
            body(pixels,next,0);
            return FACE_BODY;
        }
    }
    return FACE_HALO;
}

void face_draw_gesture(uint16_t *pixels,enum pelusa_gesture gesture,uint32_t ms) {
    if(!pixels || (unsigned)gesture>=PELUSA_GESTURES) return;
    sequence_t seq=clips[gesture].full;
    unsigned gap=gesture==PELUSA_PARPADEAR?1200:0;
    unsigned id=frame_at(seq,ms%(duration(seq)+gap));
    bool speech=gesture==PELUSA_HABLAR;
    memset(pixels,0,480*480*sizeof *pixels);
    aurora_render(pixels,ms,speech && id?52:0,speech || gesture==PELUSA_ENFADARSE);
    const uint16_t *data=gesture==PELUSA_RESPIRAR?idle_pose(ms):clips[gesture].poses[speech?0:id];
    body(pixels,data,0);
    if(speech) face_draw_mouth(pixels,id);
}

static void dot(uint16_t *pixels,int x,int y,int r,uint16_t color) {
    for(int j=-r;j<=r;j++) for(int i=-r;i<=r;i++)
        if(i*i+j*j<=r*r) pixels[(y+j)*480+x+i]=color;
}

void face_draw(uint16_t *pixels,enum codol_mood s,uint32_t ms,unsigned energy,int takes) {
    /* Dejar el centro exacto cuando no hay texto o se usan las dos bandas.
     * El aviso de modo de la BOX va debajo, a partir de y=407. */
    static const struct {
        enum pelusa_gesture gesture;
        int dy;
        const char *label;
        uint16_t color;
    } scene[MOODS]={
        [REST]     ={PELUSA_DORMIR,      16,"DESCANSO",  0x957e},
        [READY]    ={PELUSA_SALUDAR,     16,"LISTO",     0xb6ff},
        [LISTENING]={PELUSA_ESCUCHAR,     0,NULL,        0},
        [THINKING] ={PELUSA_PENSAR,       0,"PENSANDO",  0xd61f},
        [SPEAKING] ={PELUSA_HABLAR,       0,NULL,        0},
        [LEARNING] ={PELUSA_PREGUNTAR,    0,"APRENDIENDO",0xbd9f},
        [FAILURE]  ={PELUSA_DUDA,       -16,"REPITE",    0xfcbb}
    };
    if(!pixels || (unsigned)s>=MOODS) return;
    memset(pixels,0,480*480*sizeof *pixels);
    face_draw_halo(pixels,s,ms,energy);
    enum pelusa_gesture gesture=scene[s].gesture;
    const uint16_t *data;
    if(s==SPEAKING) data=pelusa_hablar[0];
    else if(s==LISTENING) data=listening_pose(ms);
    else if(s==READY && ms>=duration(clips[gesture].full))
        data=idle_pose(ms-duration(clips[gesture].full));
    else data=pose(gesture,ms);
    body(pixels,data,scene[s].dy);
    if(s==SPEAKING) face_draw_mouth(pixels,opening(energy));
    uint16_t color=scene[s].color;
    if(scene[s].label)
        letters(pixels,scene[s].label,scene[s].dy<0?356:96,3,20,color);
    if(s==THINKING) {
        float t=(ms%60000)*.006f;
        for(int i=-1;i<=1;i++) dot(pixels,240+i*21,370-(int)(6*sinf(t-i*1.6f)),5,color);
    }
    if(s==LEARNING) for(int i=0;i<3;i++) {
        dot(pixels,210+30*i,370,8,color);
        if(i>=takes) dot(pixels,210+30*i,370,5,0);
    }
}
