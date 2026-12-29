#pragma once
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include "face.h"

/* El brillo se calcula en la periferia. Una muestra por dirección define
 * color y profundidad. Las filas del LCD solo requieren aritmética entera
 * dentro del bucle de píxeles. La tarea de pantalla posee ambas tablas. */
enum { AURORA_RADIUS = 240, AURORA_QUARTER = 128 };
typedef struct { uint8_t r, g, b, fall; } aurora_beam;
static aurora_beam aurora_ring[4 * AURORA_QUARTER];

/* El radio útil se mantiene aunque crezca la zona visible del degradado.
 * En ESP32-S3 estas tablas evitan calcular divisiones y raíces por cuadro. */
static struct {
    uint8_t fade[256];
    uint8_t first[AURORA_RADIUS+1], last[AURORA_RADIUS+1];
    uint16_t reciprocal[AURORA_RADIUS*2+1];
    bool ready;
} aurora_map;

static void aurora_prepare(void)
{
    enum { R=AURORA_RADIUS, INNER=CODOL_FACE_CONTENT_RADIUS };
    if(aurora_map.ready) return;
    for(int y=0;y<=R;y++) {
        aurora_map.last[y]=(uint8_t)sqrtf((float)(R*R-y*y));
        aurora_map.first[y]=y>INNER?0:1+(int)sqrtf((float)(INNER*INNER-y*y));
    }
    for(int d=INNER+1;d<=2*R;d++)
        aurora_map.reciprocal[d]=(AURORA_QUARTER*65536+d/2)/d;
    /* Caída cúbica suave, con pendiente cero en ambos extremos. */
    for(unsigned u=0;u<256;u++) {
        float t=u*(1.f/255.f);
        aurora_map.fade[u]=(uint8_t)(.5f+255.f*(1.f-t)*(1.f-t)*(1.f+2.f*t));
    }
    aurora_map.ready=true;
}

static uint8_t aurora_channel(float light, float glint, float max)
{
    /* Reservar margen para el tramado antes de convertir a RGB565. */
    float value=light+glint*(1.f-light/255.f);
    return (uint8_t)(value<max?value:max);
}

static void aurora_profile(uint32_t ms, unsigned energy, bool speaking)
{
    static const uint8_t cool[4][3] = {
        {24,234,244}, {36,116,255}, {120,65,255}, {242,80,221}
    };
    static const uint8_t warm[4][3] = {
        {108,94,255}, {205,73,246}, {255,80,140}, {255,175,70}
    };
    const uint8_t (*palette)[3] = speaking ? warm : cool;
    const float tau = 6.28318530718f;
    const float t = (ms % 120000) * (tau / 120000.f);
    const float v = sqrtf((energy > 100 ? 100 : energy) * .01f);
    /* Los máximos de luz avanzan a distintas velocidades. El color viaja
     * más despacio para que una sílaba cambie sobre todo el ancho del halo. */
    const float phase[] = {7*t, -11*t+.8f, 27*t, -39*t+1.f, 46*t-1.6f, -57*t+.2f};
    const int waves[] = {1, 2, 2, 3, 5, 7};
    float sn[6], co[6], ds[6], dc[6];
    for(int k=0;k<6;k++) {
        float step = waves[k] * (tau / (4*AURORA_QUARTER));
        sn[k]=sinf(phase[k]); co[k]=cosf(phase[k]);
        ds[k]=sinf(step); dc[k]=cosf(step);
    }
    for(int i=0;i<4*AURORA_QUARTER;i++) {
        float hue = 1.5f + .56f*sn[0] + .93f*sn[1];
        float swell = .5f + .13f*sn[2] + .18f*sn[3] + .12f*sn[4] + .07f*sn[5];
        swell = swell*swell*(3.f-2.f*swell);
        int j = (int)hue;
        float f = hue-j;
        float width = 20.f + 6.f*swell + v*(14.f+28.f*swell);
        float gain = .28f + .14f*swell + v*(.14f+.44f*swell);
        float glint = 72.f*v*swell*swell;
        float a = (1.f-f)*gain, b = f*gain;
        const uint8_t *lo = palette[j], *hi = palette[j+1];
        /* Normalizar R²-r² a 0..256, con la caída en punto fijo Q12. */
        aurora_ring[i] = (aurora_beam){
            aurora_channel(a*lo[0]+b*hi[0],glint,248.f),
            aurora_channel(a*lo[1]+b*hi[1],glint,252.f),
            aurora_channel(a*lo[2]+b*hi[2],glint,248.f),
            (uint8_t)(.5f + 1048576.f/(width*(2*AURORA_RADIUS-width)))
        };
        for(int k=0;k<6;k++) {
            float next=sn[k]*dc[k]+co[k]*ds[k];
            co[k]=co[k]*dc[k]-sn[k]*ds[k];
            sn[k]=next;
        }
    }
}

static inline uint16_t aurora_pixel(aurora_beam light, unsigned depth, unsigned dither)
{
    unsigned u=(depth*light.fall)>>12;
    if(u>=256) return 0;
    /* El tramado fijo suaviza RGB565 sin parpadeos en las sombras. */
    unsigned alpha=aurora_map.fade[u];
    unsigned r=(light.r*alpha+dither*128)>>11;
    unsigned g=(light.g*alpha+dither*64)>>10;
    unsigned b=(light.b*alpha+dither*128)>>11;
    return (uint16_t)((r<<11) | (g<<5) | b);
}

static void aurora_render(uint16_t *pixels, uint32_t ms, unsigned energy, bool speaking)
{
    static const uint8_t bayer[4][4]={{0,8,2,10},{12,4,14,6},{3,11,1,9},{15,7,13,5}};
    enum { R=AURORA_RADIUS, Q=AURORA_QUARTER };
    aurora_prepare();
    aurora_profile(ms,energy,speaking);
    for(int y=0;y<480;y++) {
        int dy=y-R, ay=dy<0?-dy:dy;
        int outer=aurora_map.last[ay];
        int inner=aurora_map.first[ay];
        uint16_t *row=pixels+y*480;
        const uint8_t *dither=bayer[y&3];
        for(int dx=inner;dx<=outer;dx++) {
            /* Proyección continua por cuadrantes sin atan2 por píxel. */
            int offset=(ay*aurora_map.reciprocal[dx+ay]+32768)>>16;
            int i=dy<0?-offset:offset;
            unsigned depth=R*R-dy*dy-dx*dx;
            row[R-dx]=aurora_pixel(aurora_ring[2*Q-i],depth,dither[(R-dx)&3]);
            if(dx<R) row[R+dx]=aurora_pixel(aurora_ring[(4*Q+i)%(4*Q)],depth,dither[(R+dx)&3]);
        }
    }
}
