#include "face.h"
#include "aurora.h"
#include "letters.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* All coordinates are in the LCD's physical pixel grid. No heap or font assets. */
static uint16_t *canvas;

static uint16_t rgb(uint32_t c) {
    return (uint16_t)(((c>>8)&0xf800)|((c>>5)&0x7e0)|((c>>3)&31));
}
static uint32_t mix(uint32_t a, uint32_t b, unsigned t) {
    unsigned v=256-t;
    return (((a&0xff00ff)*v+(b&0xff00ff)*t)>>8&0xff00ff)
         | (((a&0xff00)*v+(b&0xff00)*t)>>8&0xff00);
}
static void span(int x,int y,int n,uint32_t color) {
    if ((unsigned)y>=480 || n<1 || x>=480) return;
    if (x<0) { n+=x; x=0; }
    if (x+n>480) n=480-x;
    uint16_t c=rgb(color);
    for (int i=0;i<n;++i) canvas[480*y+x+i]=c;
}
static void pill(int x,int y,int w,int h,uint32_t a,uint32_t b) {
    int r=(w<h?w:h)/2;
    for (int j=0;j<h;++j) {
        int d=j<r?r-j-1:(j>=h-r?j-h+r:0);
        int edge=r-(int)sqrtf((float)(r*r-d*d));
        span(x-w/2+edge,y-h/2+j,w-2*edge,mix(a,b,256*j/h));
    }
}
static void dot(int x,int y,int r,uint32_t c) { pill(x,y,2*r,2*r,c,c); }
static void arc(int x,int y,int w,int h,int r,uint32_t c) {
    for(int i=-w;i<=w;i+=2) dot(x+i,y+h*(w*w-i*i)/(w*w),r,c);
}
static void spark(int x,int y,int r,uint32_t c) {
    for(int i=-r;i<=r;++i) {
        int a=1+(r-abs(i))*(r-abs(i))/r;
        span(x-a,y+i,2*a,c);
    }
}
/* Elliptical corners with a flat middle. The light is high on the left,
 * with a narrow reflected edge along the bottom of the ceramic pieces. */
static void shell(int x,int y,int rx,int ry,int flat,int tilt,uint32_t top,uint32_t base) {
    for(int j=-ry;j<=ry;j++) {
        float d=sqrtf((float)(ry*ry-j*j));
        int w=flat+(int)((rx-flat)*d/ry+0.5f);
        int cx=x+tilt*j/ry;
        int v=(j+ry)*256/(2*ry);
        uint32_t fill=mix(top,base,(unsigned)(v*v/256));
        if(w<2) {span(cx-w,y+j,2*w+1,fill);continue;}
        uint16_t *row=canvas+480*(y+j)+cx;
        int light=w*3/4;
        for(int i=-w;i<=w;i++) {
            int dx=i+w-light;
            int edge=dx*dx*100/(w*w);
            row[i]=rgb(mix(fill,base,(unsigned)edge));
        }
    }
}

static void eye(int x,int y,int blink,int gaze,uint32_t tint) {
    int h=6+blink*24/100;
    pill(x,y,44,2*h,0xf2ffff,tint);
    if(h>12) {
        pill(x+gaze/2,y,30,2*h-12,0x040b22,0x142260);
        dot(x-5,y-h/3,7,0xffffff);
        dot(x+7,y+h/4,3,0x77edff);
    }
}

static void pebble(enum codol_mood state,uint32_t ms,float t) {
    int y=211+(int)(6*sinf(t*2.35f));
    int gaze=(int)(6*sinf(t*.82f));
    int blink=abs((int)(ms%3740)-2830);
    int open=blink<115?blink*100/115:100;
    bool rest=state==REST, sad=state==FAILURE, thinking=state==THINKING;
    uint32_t tint=rest?0x8db4ff:sad?0xff839d:thinking?0xae89ff:0x42dbff;
    uint32_t ice=rest?0xafc8ec:0xfffffe;
    uint32_t edge=rest?0x58638c:0x9284da;
    if(rest) y+=13;
    if(thinking) gaze=7;
    if(!thinking) {
        shell(240,377,86,8,0,0,0x211c50,0x070621);
        shell(240,376,54,4,0,0,0x474383,0x141638);
    }
    if(!rest && !sad) {
        spark(88,167,10+(int)(4*sinf(3*t)),0x70e2ff);
        spark(369,129,12+(int)(4*cosf(4*t)),0xdbcaff);
        spark(392,144,5,0xa589ff);
        dot(99,145,3,0x5792ff);
        dot(379,292,3,0x957bf3);
    }
    /* Feet, torso and floating hands. */
    for(int side=-1;side<=1;side+=2) {
        int lift=side==1&&!rest&&!sad?(int)(9*cosf(t*3.f))-11:4;
        shell(240+side*35,y+127,25,15,4,side*3,0xe3edff,edge);
        shell(240+side*94,y+94+lift,19,30,1,-side*10,ice,edge);
    }
    shell(240,y+91,67,48,13,0,ice,edge);
    shell(240,y+100,47,26,6,0,ice,0xc0cef9);
    pill(240,y+108,32,14,0x3c337f,0x7561ed);
    pill(240,y+107,20,6,tint,0xffffff);

    /* Small, illuminated antenna and the two earpieces. */
    pill(240,y-81,9,38,0xc3bbff,0x715ba5);
    dot(240,y-98,13,0x7763d4);
    dot(240,y-99,10,tint);
    dot(237,y-102,4,0xffffff);
    for(int side=-1;side<=1;side+=2) {
        pill(240+side*119,y+5,28,65,0xaf8bff,0x423498);
        pill(240+side*129,y+5,10,37,0xf2faff,0x87a9ff);
    }
    shell(240,y,125,86,36,0,ice,edge);
    shell(240,y+1,116,76,37,0,ice,0xcad3ff);
    shell(240,y+3,108,66,39,0,0x545584,0xaba7f6);
    shell(240,y+3,105,63,38,0,0x10183d,0x060b25);
    for(int side=-1;side<=1;side+=2) {
        int x=240+side*49+gaze;
        if(rest) arc(x,y+5,19,8,4,tint);
        else if(sad) {
            for(int i=-14;i<=14;i+=2) {
                dot(x+i,y+i,5,tint);dot(x+i,y-i,5,tint);
            }
        } else eye(x,y-(thinking?12:1),open,gaze,tint);
        pill(240+side*71,y+36,21,8,rest?0x5556ac:0xf68db3,rest?0x45438b:0xfe628a);
    }
    if(rest || thinking) dot(240+gaze,y+29,6,tint);
    else arc(240+gaze,y+(sad?34:23),15,sad?-8:10,4,sad?tint:0xd9faff);
    if(rest) {
        spark(346,117,13,0x8a98ff);
        spark(365,98,6,0xb3ceff);
    }
}

void face_draw(uint16_t *pixels,enum codol_mood s,uint32_t ms,unsigned energy,int takes) {
    static const char *const labels[MOODS]={
        "DESCANSO","LISTO","ESCUCHANDO","PENSANDO","HABLANDO","APRENDIENDO","REPITE"};
    static const uint32_t colors[MOODS]={0x93acf5,0xb3dfff,0x7ceeff,0xd3c2ff,0xffc7aa,0xbcb2ff,0xff96ae};
    if (!pixels || (unsigned)s>=MOODS) return;
    canvas=pixels;
    float t=(ms%60000)*.001f;
    if(energy>100) energy=100;
    bool voice=s==LISTENING || s==SPEAKING || s==LEARNING;
    if(voice) {
        aurora_render(pixels,ms,energy,s==SPEAKING);
    } else {
        memset(pixels,0,480*480*sizeof *pixels);
        for(int y=15;y<466;++y) {
            int dy=y-240, x=(int)sqrtf((float)(225*225-dy*dy));
            span(240-x,y,2*x,mix(0x000008,0x0d0b22,(unsigned)(y/2)));
        }
        aurora_rim(pixels,(ms%120000)*(6.28318530718f/120000.f),s==REST?0.f:.58f,s==FAILURE);
        pebble(s,ms,t);
    }
    if(s==THINKING) {
        for(int i=-1;i<=1;i++) dot(240+i*21,382-(int)(6*sinf(6*t-i*1.6f)),5,colors[s]);
    }
    letters(pixels,labels[s],voice?78:60,3,20,rgb(colors[s]));
    if(s==LEARNING) {
        for(int i=0;i<3;i++) {
            dot(210+30*i,376,8,colors[s]);
            if(i>=takes) dot(210+30*i,376,5,0x000000);
        }
    } else if(voice) {
        for(int i=-3;i<=3;i++) {
            int v=(int)((4-abs(i))*(1.1f+.8f*sinf(t*10+i*.91f))*(.4f+energy*.035f));
            pill(240+i*10,375,5,6+v,colors[s],s==SPEAKING?0xfd7893:0x7b84ff);
        }
    }
}
