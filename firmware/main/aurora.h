#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <math.h>
#include <string.h>

/* RGB con margen para sumar luces antes de cuantizar a RGB565. */
static inline uint16_t aurora_rgb(unsigned r, unsigned g, unsigned b)
{
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return (uint16_t)(((r & 248) << 8) | ((g & 252) << 3) | (b >> 3));
}

/* Halo interior. El radio al cuadrado permite recorrer sólo dos franjas
 * por fila. La tabla codifica el brillo a intervalos de un octavo de píxel. */
static void aurora_rim(uint16_t *pixels, float t, float volume, bool speaking)
{
    const int c = (int)(256.f * cosf(t*6.f));
    const int s = (int)(256.f * sinf(t*6.f));
    const int gain = (int)(177 + 49*volume + 26*sinf(t*52.f));
    uint8_t fall[256];
    for (int i=0; i<256; i++) {
        const float h=(float)i*.125f-6.f;
        const float k=1.f/(1.f+h*h*.0625f);
        const float v=1.f/(1.f+h*h*.78f);
        fall[i]=(uint8_t)(gain*(.24f*k+.76f*v));
    }
    for (int y=0;y<480;y++) {
        int dy=y-240, q=240*240-dy*dy;
        int outer=(int)sqrtf((float)q);
        int inner=q>=15360?(int)sqrtf((float)(q-15360))+1:0;
        uint16_t *row=pixels+y*480;
        for (int dx=inner;dx<=outer;dx++) {
            int light=fall[(q-dx*dx)/60];
            for(int side=-1;side<=1;side+=2) {
                int x=240+side*dx;
                if(x>=480) continue;
                int u=(side*dx*c-dy*s)>>8;
                int v=(side*dx*s+dy*c)>>8;
                int r=138+u/2, g=127-u/3-v/4, b=223-v/8;
                if(speaking) { r=177+u/3; g=122-u/3; b=186-v/4; }
                row[x]=aurora_rgb(r*light>>8,g*light>>8,b*light>>8);
            }
        }
    }
}

/* Una columna de luz en Q4. El núcleo sigue el centro con precisión
 * subpíxel y la cola se abre sólo en el lado interior de la cinta. */
typedef struct { uint16_t r,g,b; } aurora_light;
static void aurora_strand(aurora_light *light, int center, int tail,
                           int gain, uint32_t color, int width)
{
    const int spread=width+398, end=center+tail;
    int a=(center<end?center:end)-spread, b=(center>end?center:end)+spread;
    a=a<0?0:a>>4;
    b=b>16*219?219:b>>4;
    const unsigned r=color>>16, g=(color>>8)&255, bl=color&255;
    const int soft=65536/spread, core=65536/width;
    const int fan=65536/(tail>=0?tail+144:144-tail);
    for(int y=a;y<=b;y++) {
        int delta=(y<<4)-center, d=delta<0?-delta:delta;
        int f=256-d*soft/256;
        int k=256-d*core/256;
        int h=256-d*fan/256;
        if(f<0) f=0;
        if(k<0) k=0;
        if(h<0) h=0;
        if((tail^delta)<0) h=k;
        int power=((f*f>>10)+(k*k>>9)+(h*h>>9))*gain>>8;
        unsigned white=(unsigned)(k*gain)>>10;
        light[y].r+=(r*power>>8)+white;
        light[y].g+=(g*power>>8)+white;
        light[y].b+=(bl*power>>8)+white;
    }
}

static void aurora_render(uint16_t *pixels, uint32_t ms, unsigned energy, bool speaking)
{
    if(!pixels) return;
    memset(pixels,0,480*480*sizeof *pixels);
    const float volume=(energy>100?100:energy)*.01f;
    /* Frecuencias enteras sobre un ciclo de dos minutos, sin saltos.
     * Rotar cuatro fasores por columna evita trigonometría en ambos bucles. */
    const float t=(ms%120000)*(6.28318530718f/120000.f);
    const float amp=(3.f+88.f*sqrtf(volume))*(speaking?1.06f:1.f);
    const float phase[4]={t*(speaking?-78.f:63.f), t*(speaking?63.f:-51.f)+1.25f,
                          t*(speaking?44.f:-36.f)+2.6f, t*(speaking?-41.f:33.f)-.4f};
    const float rate[4]={7.6f,10.2f,5.3f,14.6f};
    float sn[4],co[4],step_sn[4],step_co[4];
    for(int k=0;k<4;k++) {
        sn[k]=sinf(phase[k]-rate[k]);
        co[k]=cosf(phase[k]-rate[k]);
        step_sn[k]=sinf(rate[k]/222.f);
        step_co[k]=cosf(rate[k]/222.f);
    }
    static const uint32_t cool[5]={0x087dff,0x682bff,0x10f6ea,0xe82aa4,0xff5d2d};
    static const uint32_t warm[5]={0xff7137,0xd947cd,0x806aff,0x1ed6ff,0xfe406f};
    const uint32_t *palette=speaking?warm:cool;
    aurora_rim(pixels,t,volume,speaking);
    aurora_light light[220];
    for(int x=18;x<463;x++) {
        memset(light,0,sizeof light);
        const float u=(x-240)*(1.f/222.f);
        const float taper=1.f-u*u;
        const float env=amp*taper*taper;
        const float a=sn[0], b=sn[1], c=sn[2], d=sn[3];
        for(int k=0;k<4;k++) {
            float next=sn[k]*step_co[k]+co[k]*step_sn[k];
            co[k]=co[k]*step_co[k]-sn[k]*step_sn[k];
            sn[k]=next;
        }
        const float pivot=110.f+env*.15f*c;
        const float shape[5]={.69f*a+.22f*b, -.66f*a+.21f*c,
                              .62f*b+.24f*d, -.57f*b-.27f*c, .43f*d-.16f*a};
        for(int j=0;j<5;j++) {
            float side=(j==0||j==2)?-u:u;
            float hue=j==4?.60f+.81f*u:.78f+side*.87f;
            if(hue<.04f) hue=.04f;
            if(hue>1.f) hue=1.f;
            const int gain=(int)(taper*(123.f+119.f*volume)*hue);
            const int mid=(int)((pivot+shape[j]*env)*16.f);
            const int tail=(int)((-shape[j]+.13f*d)*env*17.f);
            aurora_strand(light,mid,tail,gain,palette[j],49+(int)(volume*36));
        }
        for(int y=0;y<220;y++) {
            aurora_light v=light[y];
            if(v.r|v.g|v.b) pixels[(130+y)*480+x]=aurora_rgb(v.r,v.g,v.b);
        }
    }
}
