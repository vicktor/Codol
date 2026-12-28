#include "face.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* All coordinates are in the LCD's physical pixel grid. No heap or font assets. */
static uint16_t *canvas;
static const uint32_t ink=0x060f20;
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
void face_draw(uint16_t *pixels,enum codol_mood s,uint32_t ms,unsigned energy,int takes) {
    static const uint32_t colors[MOODS]={0x79aafb,0x2cc8fe,0x31ebcb,0xc3a3ff,0xffac63,0xe6ca73,0xff657a};
    if (!pixels || (unsigned)s>=MOODS) return;
    canvas=pixels;
    memset(pixels,0,480*480*sizeof(*pixels));
    uint32_t hue=colors[s], light=mix(hue,0xffffff,162);
    float t=(ms%60000)*.001f;
    if (energy>100) energy=100;
    for(int y=1;y<480;++y) {
        int dy=y-240, x=(int)sqrtf((float)(240*240-dy*dy));
        span(240-x,y,2*x,mix(ink,0x10213a,(unsigned)(y/2)));
    }
    int bob=(int)(4*sinf(t*2.7f)), gaze=(int)(8*sinf(t*.82f));
    int blink=abs((int)(ms%3740)-2830);
    int h=(blink<120?16+blink*84/120:100);
    for(int side=-1;side<=1;side+=2) {
        int x=240+side*87+gaze, y=210+bob;
        if(s==REST) arc(x,y+21,33,15,8,hue);
        else if(s==SPEAKING) arc(x,y+7,36,-28,11,light);
        else if(s==FAILURE) {
            for(int j=-1;j<=1;j+=2) for(int i=-24;i<=24;i+=3) dot(x+i,y+i*j,8,hue);
        } else {
            if(s==THINKING) { y-=17; x+=12; }
            if(s==LEARNING && side==1) { arc(x,y+3,32,-14,8,light); continue; }
            pill(x,y,68,h,light,hue);
            if(h>60) {
                pill(x+gaze/2,y+3,38,h-29,0x102740,ink);
                dot(x-5,y-h/5,8,0xffffff);
                dot(x+10,y+11,4,hue);
            }
        }
        if(s!=REST && s!=FAILURE)
            pill(x+side*27,y+65,43,9,mix(ink,hue,95),mix(ink,hue,20));
    }
    if(s==LISTENING || s==SPEAKING) {
        for(int i=-10;i<=10;++i) {
            int v=(int)((11-abs(i))*(1.1f+.8f*sinf(t*10+i*.91f))*(.4f+energy*.029f));
            pill(240+i*11,331,7,9+v,hue,light);
        }
    } else if(s==THINKING) {
        for(int i=-1;i<=1;++i) dot(240+i*36,323-(int)(9*sinf(6*t-i*1.6f)),8,hue);
    } else if(s==FAILURE) arc(240,333,32,-10,6,hue);
    else if(s==REST) { dot(240,296,8,hue); spark(312,108,14,light); spark(346,80,7,hue); }
    else arc(240,295,41,20,7,light);
    if(s==LEARNING) {
        for(int i=0;i<3;i++) {
            dot(200+40*i,381,12,hue);
            if(i>=takes) dot(200+40*i,381,8,ink);
        }
    } else if(s==READY) {spark(345,111,15,light);spark(369,129,6,hue);}
    else if(s==LISTENING) {
        dot(240,86,13,mix(ink,hue,70));dot(240,86,7,hue);
    }
}
