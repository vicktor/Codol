#include "sky175.h"
#include <stdlib.h>

/* Atmospheric light changes slowly in space. Evaluate it at 1/16 resolution
 * and expand a strip at a time straight into the existing PSRAM frame.
 * Only foreground particles and water on the glass need fine detail. */
enum { SIDE=480, COLS=SIDE/4+1, SUN_Y=130 };
typedef struct { int r,g,b; } rgb;
typedef struct {
    bool day, fog, snow, thunder;
    int cover, rain, wind, flash;
    uint32_t time, drift;
} sky;

static uint8_t texture[32*32], curve[256];
static uint16_t ridge[3][COLS];
static uint32_t rows[2][COLS];

static int sat(int n) { return n<0?0:n>255?255:n; }
static uint32_t random32(uint32_t *s)
{
    *s ^= *s<<13;
    *s ^= *s>>17;
    *s ^= *s<<5;
    return *s;
}

static int noise(uint32_t x, uint32_t y)
{
    /* Tiled value noise in Q8 coordinates. Unsigned wrap also works for
     * negative offsets and when the millisecond clock rolls over. */
    unsigned i=(x>>8)&31, j=(y>>8)&31, next=(i+1)&31;
    const uint8_t *a=texture+j*32, *b=texture+((j+1)&31)*32;
    int u=curve[x&255], v=curve[y&255];
    int top=a[i]*(256-u)+a[next]*u, bottom=b[i]*(256-u)+b[next]*u;
    return (top*(256-v)+bottom*v)>>16;
}

static void init(void)
{
    if(curve[255]) return;
    uint32_t seed=735117;
    for(unsigned i=0;i<sizeof texture;i++) texture[i]=(uint8_t)random32(&seed);
    for(int i=0;i<256;i++) curve[i]=(uint8_t)(i*i*(768-2*i)>>16);
    for(unsigned k=0;k<3;k++) for(unsigned i=0;i<COLS;i++) {
        unsigned x=i*4, z=k*1399;
        int h=(noise(3*x,z)*10+noise(10*x,z)*6+noise(26*x,z)*3+noise(78*x,z))/64;
        ridge[k][i]=(uint16_t)(135+32*(int)k+h+(240-abs((int)x-240))/7);
    }
}

static rgb tint(rgb a, rgb b, int t)
{
    int u=256-t;
    return (rgb){ (a.r*u+b.r*t)>>8,(a.g*u+b.g*t)>>8,(a.b*u+b.b*t)>>8 };
}

static int clouds(const sky *s, unsigned x, unsigned y)
{
    uint32_t u=3*x-s->drift+1480, v=6*y+675;
    /* Offset and shear each octave so the grid isn't visible. The top
     * octave moves independently to change the shape of the cloud. */
    return (8*noise(u,v)+4*noise(2*u+y,2*v+x+715)+2*noise(5*u,5*v-x)
            +noise(11*u,10*v+x+s->time/33))/15;
}

static rgb sunlight(const sky *s, rgb c, int x, int y)
{
    int dx=x-240, dy=y-SUN_Y, d=dx*dx+dy*dy;
    if(s->day) {
        /* Long rays around a small white-hot disc. */
        unsigned theta=(unsigned)(abs(dx)*1024/(abs(dx)+abs(dy)+1));
        int rays=noise(theta*6,s->time/9)+noise(theta*15,s->time/17);
        int bloom=(204+rays/3)*2900/(2900+d);
        c=tint(c,(rgb){255,215,132},sat(bloom));
        c=tint(c,(rgb){255,251,202},sat(690000/(d+900)-21));
        return tint(c,(rgb){255,255,255},sat((1350-d)/2));
    }
    c=tint(c,(rgb){143,181,235},360000/(d+1500));
    int offset=(dx-13)*(dx-13)+(dy+8)*(dy+8);
    rgb moon=tint((rgb){53,81,138},(rgb){248,251,255},sat((offset-950)/2));
    return tint(c,moon,sat(1300-d));
}

static uint32_t sample_at(const sky *s, int i, int y)
{
    int x=i*4, dx=abs(x-240);
    rgb ink=s->day?(rgb){6,25,48}:(rgb){3,9,24};
    if(y>=260) {
        ink=tint(ink,(rgb){1,6,16},y-260);
        if(y>=312) return ((uint32_t)ink.r<<20)|((uint32_t)ink.g<<10)|(uint32_t)ink.b;
    }
    rgb c=s->day ? tint((rgb){8,71,163},(rgb){135,222,255},sat(y*5/4))
                 : tint((rgb){5,7,30},(rgb){44,66,136},sat(y));
    if(s->cover<175 && !s->fog) c=sunlight(s,c,x,y);
    int n=clouds(s,(unsigned)x,(unsigned)y);
    int h=n+s->cover-255;
    if(s->cover<175 && !s->fog) h+=(dx-130)/6+(y-130)/5;
    if(s->cover<120) h-=sat(98-dx-abs(y-SUN_Y))/2;
    if(h>0) {
        int light=sat(292-h*2+(170-y)/3);
        rgb shadow=s->day?(rgb){38,64,100}:(rgb){9,14,39};
        rgb whites=s->day?(rgb){255,253,248}:(rgb){137,160,197};
        if(s->rain) whites=s->day?(rgb){169,201,218}:(rgb){88,117,166};
        if(s->thunder) {
            shadow=(rgb){18,25,55};
            whites=s->day?(rgb){151,165,204}:(rgb){94,103,159};
        }
        c=tint(c,tint(shadow,whites,light),sat(h*9));
    }
    if(s->flash) c=tint(c,(rgb){220,226,255},s->flash);
    if(y>60) {
        rgb haze=s->day?(rgb){194,223,236}:(rgb){63,84,133};
        if(s->fog) {
            int mist=noise((unsigned)x*4-s->drift*2,16*(unsigned)y);
            c=tint(c,haze,(170+mist/3)*sat((y-60)*4)/255);
        }
        else c=tint(c,haze,sat((y-118)*2)/2);
        for(int k=0;k<3;k++) {
            int depth=y-ridge[k][i];
            if(depth<=-4) continue;
            rgb rock=tint(haze,(rgb){9,28,58},(s->day?123:94)+49*k);
            c=tint(c,rock,sat((depth+4)*48));
            if(s->fog) {
                int bank=noise(3*(unsigned)x-s->drift*3,(unsigned)(24*y+k*370));
                c=tint(c,haze,sat(2*depth+bank-50));
            }
        }
    }
    /* Leave contrast for overlaid type, with some atmosphere showing
     * through at the sides of the circular aperture. */
    int shade=sat((y-166)*4-dx/2);
    int top=sat((97-y)*5-dx/5);
    if(top>shade) shade=top;
    c=tint(c,ink,shade*15/16+sat((y-266)*8)/16);
    if(c.r>248) c.r=248;
    if(c.g>252) c.g=252;
    if(c.b>248) c.b=248;
    return ((uint32_t)c.r<<20)|((uint32_t)c.g<<10)|(uint32_t)c.b;
}

/* Three 10-bit lanes hold the weighted sum of four RGB888 samples. */
static inline uint32_t mix4(uint32_t a, uint32_t b, unsigned t)
{
    return ((a*(4-t)+b*t)>>2)&0x0ff3fcffu;
}
static inline uint16_t rgb565(uint32_t p)
{
    return (uint16_t)(((p>>12)&0xf800)|((p>>7)&0x07e0)|((p>>3)&0x001f));
}

/* Ordered dithering avoids contour bands in the dark sky. One packed
 * add applies the half-size threshold to the six-bit green channel. */
#define DITHER(n) (((n)<<20)|(((n)/2)<<10)|(n))
static const uint32_t dither[4][4]={
    {DITHER(0),DITHER(4),DITHER(1),DITHER(5)},
    {DITHER(6),DITHER(2),DITHER(7),DITHER(3)},
    {DITHER(1),DITHER(5),DITHER(0),DITHER(4)},
    {DITHER(7),DITHER(3),DITHER(6),DITHER(2)}
};
#undef DITHER

static void sky_frame(uint16_t *p, const sky *s)
{
    uint32_t *a=rows[0], *b=rows[1];
    for(int i=0;i<COLS;i++) a[i]=sample_at(s,i,0);
    for(int y=4;y<=SIDE;y+=4) {
        /* Beneath the mountains only the vertical gradient remains. */
        int span=y>312?1:COLS;
        for(int i=0;i<span;i++) b[i]=sample_at(s,i,y);
        for(unsigned j=0;j<4;j++) {
            uint32_t u=mix4(a[0],b[0],j);
            const uint32_t *d=dither[j];
            if(span==1) {
                uint16_t c0=rgb565(u+d[0]), c1=rgb565(u+d[1]);
                uint16_t c2=rgb565(u+d[2]), c3=rgb565(u+d[3]);
                for(int i=0;i<SIDE/4;i++) {
                    *p++=c0; *p++=c1; *p++=c2; *p++=c3;
                }
                continue;
            }
            for(int i=1;i<COLS;i++) {
                uint32_t v=mix4(a[i],b[i],j);
                *p++=rgb565(u+d[0]);
                *p++=rgb565(mix4(u,v,1)+d[1]);
                *p++=rgb565(mix4(u,v,2)+d[2]);
                *p++=rgb565(mix4(u,v,3)+d[3]);
                u=v;
            }
        }
        uint32_t *tmp=b; b=a; a=tmp;
    }
}

static inline void paint(uint16_t *p,int x,int y,uint16_t color,unsigned alpha)
{
    if((unsigned)x>=SIDE || (unsigned)y>=SIDE) return;
    /* Keep overlays quiet behind the small print and the temperature. */
    if((y<67 || y>=207) && abs(x-240)<145) alpha/=3;
    if(!alpha) return;
    uint16_t *dst=p+y*SIDE+x;
    const uint32_t mask=0x07e0f81fu;
    uint32_t a=(*dst*65537u)&mask, b=(color*65537u)&mask;
    uint32_t c=(((32-alpha)*a+alpha*b)>>5)&mask;
    *dst=(uint16_t)(c|(c>>16));
}

static void glint(uint16_t *p, int x, int y, int r, int light)
{
    int d=r*r;
    for(int j=-r;j<=r;j++) for(int i=-r;i<=r;i++) {
        int k=d-i*i-j*j;
        if(k>0) paint(p,x+i,y+j,0xf7ff,(unsigned)(light*k/d));
    }
}

static void lightning(uint16_t *p,const sky *s)
{
    unsigned seed=s->time/7321;
    int x=175+(int)(seed*99u%130), branch=x;
    for(int y=74;y<198;y++) {
        int dx=(noise(seed,38*(unsigned)y)-125)/60;
        x+=dx;
        int light=s->flash*sat((198-y)*6)/768;
        glint(p,x,y,5,light/6);
        paint(p,x,y,0xffff,(unsigned)light);
        if(y<126) branch=x;
        else if(y<167) {
            branch+=1+(noise(seed+453,53*(unsigned)y)-120)/60;
            paint(p,branch,y,0xe75f,(unsigned)light/2);
        }
    }
}

static void falling(uint16_t *p,const sky *s)
{
    uint32_t seed=840635;
    int count=s->snow?242:106+s->rain*4;
    for(int i=0;i<count;i++) {
        unsigned a=random32(&seed), b=random32(&seed);
        int speed=1+(a&3);
        int y=(int)(((b+s->time*(unsigned)speed*(s->snow?39u:182u))>>10)&511)-16;
        int x=(int)((a>>8)&511)-16;
        if(s->snow) {
            int wave=noise(s->time/5,b)-128;
            x+=(wave*speed)/16+(int)((s->time*(unsigned)s->wind>>12)&511);
            x=(int)((unsigned)x&511)-16;
            glint(p,x,y,speed+1,13+4*speed);
        } else {
            int length=1+speed*6;
            int slope=(s->wind+6)*3;
            int drift=y*slope;
            for(int j=0;j<length;j++,drift+=slope) {
                unsigned pos=(unsigned)drift;
                int col=(int)(((unsigned)x+(pos>>9))&511)-16;
                unsigned alpha=(unsigned)(2+j*3/4);
                unsigned edge=(alpha*(pos&511))>>9;
                paint(p,col,y+j,0xd75f,alpha-edge);
                paint(p,col+1,y+j,0xd75f,edge);
            }
        }
    }
}

static void glass(uint16_t *p,const sky *s)
{
    uint32_t seed=16191;
    for(int k=0;k<42+s->rain*2;k++) {
        unsigned a=random32(&seed), b=random32(&seed);
        int x=(int)(a%SIDE), y=(int)(b%SIDE);
        int r=2+(int)((a>>16)%4);
        if(k%7==0) {
            /* Drops cling, gather water, then accelerate down the glass.
             * The thinning track behind them catches the sky. */
            unsigned phase=((b+s->time*(2+(a&3)))>>4)&1023;
            y=(int)(phase*phase/1748)-25;
            r=6+(int)((a>>9)%6);
            for(int j=1;j<=r*9;j++) {
                int col=x+noise(a,(unsigned)(y-j)*13)/45-2;
                unsigned light=(unsigned)(9-j/r);
                paint(p,col-1,y-j,0x0885,light);
                paint(p,col,y-j,0xe77f,light);
                paint(p,col+1,y-j,0xe77f,light/2);
            }
        }
        /* A moving drop stretches upwards. The convex surface projects an
         * inverted horizon under a dark rim and a small specular glint. */
        int rr=r*r, tail=r>=6?r+r/2:r;
        for(int j=-tail;j<=r;j++) {
            int v=j<0?j*r/tail:j;
            for(int i=-r;i<=r;i++) {
                int d=i*i+v*v;
                if(d>rr) continue;
                int h=(v*12+i*3)/r, rim=d*16/rr;
                if(rim>11) paint(p,x+i,y+j,0x0024,(unsigned)(30-rim));
                else if(h<2) paint(p,x+i,y+j,0x0024,(unsigned)(5-h));
                else paint(p,x+i,y+j,0xc73f,(unsigned)(2+h*2));
            }
        }
        glint(p,x-r/3,y-tail/2,1+r/4,32);
        if(r>=4) glint(p,x+r/3,y+r/2,1+r/5,21);
    }
}

void sky175_draw(uint16_t *pixels, unsigned code, bool day, unsigned rain10,
                 unsigned wind, uint32_t ms)
{
    init();
    sky s={.day=day,.time=ms,.wind=wind>120?120:(int)wind,
           .fog=code==45 || code==48, .thunder=code>=95 && code<=99,
           .snow=(code>=71 && code<=77) || code==85 || code==86};
    s.drift=(ms*(unsigned)(12+s.wind))>>9;
    if(!s.snow && (rain10 || (code>=51 && code<=67) || (code>=80 && code<=82) || s.thunder))
        s.rain=6+(rain10>54?54:(int)rain10);
    if(s.thunder) {
        unsigned t=ms%7321;
        s.flash=t<740?sat(92-abs((int)t-368)/4):0;
        s.rain+=14;
    }
    s.cover=s.thunder?213:s.rain?198:s.snow?184:s.fog?173:
            code==3?175:code==2?140:code==1?105:59;
    sky_frame(pixels,&s);
    if(!day && s.cover<=140) {
        uint32_t seed=327671;
        for(int i=0;i<110;i++) {
            int x=(int)(random32(&seed)%SIDE), y=(int)(random32(&seed)%192);
            if(abs(x-240)<38 && abs(y-SUN_Y)<38) continue;
            if(code && clouds(&s,(unsigned)x,(unsigned)y)+s.cover>=255) continue;
            glint(pixels,x,y,1+i%3,8+noise(ms/5,seed)/11);
        }
    }
    if(s.flash) lightning(pixels,&s);
    if(s.rain || s.snow) falling(pixels,&s);
    if(s.rain) glass(pixels,&s);
}
