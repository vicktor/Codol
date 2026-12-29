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

static uint8_t aurora_channel(float light, float glint)
{
    return (uint8_t)(light+glint*(1.f-light/255.f));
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
        float width = 13.f + 4.f*swell + v*(6.f+45.f*swell);
        float gain = .28f + .14f*swell + v*(.14f+.44f*swell);
        float glint = 72.f*v*swell*swell;
        float a = (1.f-f)*gain, b = f*gain;
        const uint8_t *lo = palette[j], *hi = palette[j+1];
        /* Normalizar R²-r² a 0..256, con la caída en punto fijo Q12. */
        aurora_ring[i] = (aurora_beam){
            aurora_channel(a*lo[0]+b*hi[0],glint),
            aurora_channel(a*lo[1]+b*hi[1],glint),
            aurora_channel(a*lo[2]+b*hi[2],glint),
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
    /* (1-u)^3 (1+3u) se aplana en ambos extremos. El tramado fijo suaviza
     * la cuantización RGB565 sin introducir parpadeos en las sombras. */
    unsigned inv=256-u;
    unsigned alpha=((inv*inv>>8)*(inv*(256+3*u)>>8))>>8;
    unsigned r=(light.r*alpha+dither*128)>>11;
    unsigned g=(light.g*alpha+dither*64)>>10;
    unsigned b=(light.b*alpha+dither*128)>>11;
    return (uint16_t)(((r>31?31:r)<<11) | ((g>63?63:g)<<5) | (b>31?31:b));
}

static void aurora_render(uint16_t *pixels, uint32_t ms, unsigned energy, bool speaking)
{
    static const uint8_t bayer[4][4]={{0,8,2,10},{12,4,14,6},{3,11,1,9},{15,7,13,5}};
    enum { R=AURORA_RADIUS, INNER=CODOL_FACE_CONTENT_RADIUS, Q=AURORA_QUARTER };
    aurora_profile(ms,energy,speaking);
    for(int y=0;y<480;y++) {
        int dy=y-R, ay=dy<0?-dy:dy;
        int outer=(int)sqrtf((float)(R*R-dy*dy));
        int inner=ay>INNER?0:1+(int)sqrtf((float)(INNER*INNER-dy*dy));
        uint16_t *row=pixels+y*480;
        const uint8_t *dither=bayer[y&3];
        for(int dx=inner;dx<=outer;dx++) {
            /* Proyección continua por cuadrantes sin atan2 por píxel. */
            int offset=(Q*ay+(dx+ay)/2)/(dx+ay);
            int i=dy<0?-offset:offset;
            unsigned depth=R*R-dy*dy-dx*dx;
            row[R-dx]=aurora_pixel(aurora_ring[2*Q-i],depth,dither[(R-dx)&3]);
            if(dx<R) row[R+dx]=aurora_pixel(aurora_ring[(4*Q+i)%(4*Q)],depth,dither[(R+dx)&3]);
        }
    }
}
