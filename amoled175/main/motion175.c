#include "motion175.h"

/* Traces and real samples share this entire classifier. No floating point,
 * heap or clock calls. All time comparisons allow the ms counter to wrap. */
enum {
    GAP_MS=65, SETTLE_LIFT=320, SETTLE_TABLE=480, LIFT_TIMEOUT=1800,
    MUTE_MS=180, RELEASE_MS=320, COOLDOWN=950
};
static int limit(int a,int max) { return a>max?max:a< -max?-max:a; }
static int sq(int x) { return x*x; }
static int norm2(int x,int y,int z) { return sq(x)+sq(y)+sq(z); }

void motion175_reset(motion175_t *m,bool from_table) {
    *m=(motion175_t){.armed=from_table,.on_table=from_table};
}

/* Count alternating impulses of the residual acceleration. A tap and its
 * immediate recoil count as one peak, not two. */
static bool shaking(motion175_t *m,uint32_t t,int x,int y,int z) {
    if(norm2(x,y,z)<sq(730)) return false;
    uint32_t dt=t-m->peak_at;
    if(!m->peaks || dt>245) m->peaks=1;
    else {
        if(dt<65 || x*m->px+y*m->py+z*m->pz > -sq(540)) return false;
        ++m->peaks;
    }
    m->px=x; m->py=y; m->pz=z; m->peak_at=t;
    return m->peaks>=4;
}

/* Case knocks have short peaks predominantly normal to the screen. Require
 * quiet before, between and after them. Reject sustained motion and rebound. */
static bool double_tap(motion175_t *m,uint32_t t,int x,int y,int z) {
    uint32_t age=t-m->impact_at;
    bool quiet=norm2(x,y,z)<sq(220);
    if(m->impact) {
        if(age>55 || sq(x)+sq(y)>sq(500)) {
            m->impact=false; m->taps=0;
        } else if(quiet) {
            m->impact=false; ++m->taps;
        }
        m->quiet=t;
        return false;
    }
    if(m->taps==1 && age>420) m->taps=0;
    if(quiet) return m->taps==2 && t-m->quiet>=90;
    if(t-m->quiet>=75 && sq(z)>=sq(510) && sq(x)+sq(y)<sq(350) &&
       (!m->taps || (m->taps==1 && age>=115))) {
        m->impact=true;
        m->impact_at=t;
    } else m->taps=0;
    m->quiet=t;
    return false;
}

uint32_t motion175_feed(motion175_t *m,uint32_t t,int x,int y,int z) {
    /* Bound products even if a sensor adapter supplies a garbage value. */
    x=limit(x,8000); y=limit(y,8000); z=limit(z,8000);
    uint32_t dt=t-m->previous;
    if(m->started && !dt) return 0;
    if(m->started && dt>GAP_MS) {
        /* Missing samples are not evidence of stillness. Preserve privacy
         * across bus interruptions, discard partial gesture sequences. */
        bool muted=m->muted;
        motion175_reset(m,false);
        m->muted=muted;
    }
    if(!m->started) {
        m->started=true;
        m->gx=limit(x,1000); m->gy=limit(y,1000); m->gz=limit(z,1000);
        m->quiet=t;
        dt=0;
    }
    m->previous=t;
    int mag=norm2(x,y,z), lateral=sq(x)+sq(y);
    int dx=x-m->gx,dy=y-m->gy,dz=z-m->gz;
    if(mag>=sq(680) && mag<=sq(1320)) {
        /* Quiet gravity estimate, ~70 ms time constant. Impact samples
         * outside the gravity band cannot fling Pelusa across the screen. */
        m->gx+=dx*(int)dt/(70+(int)dt);
        m->gy+=dy*(int)dt/(70+(int)dt);
        m->gz+=dz*(int)dt/(70+(int)dt);
    }
    m->tilt_x=limit(m->gx,1000); m->tilt_y=limit(m->gy,1000);
    if(m->tilt_x>-20 && m->tilt_x<20) m->tilt_x=0;
    if(m->tilt_y>-20 && m->tilt_y<20) m->tilt_y=0;

    /* Use the raw acceleration around a fixed anchor, not just its average.
     * A walk can have exactly 1 g when averaged over a complete stride. */
    bool gravity=mag>=sq(885) && mag<=sq(1115);
    bool flat=gravity && z>870 && lateral<=sq(175);
    bool tilted=gravity && z>=170 && z<=860 && lateral>=sq(530);
    /* A stationary sample just outside a threshold cannot count towards
     * the hold time after crossing it, especially when unmuting. */
    unsigned zone=(flat?4u:0u)|(tilted?2u:0u)|(z>=240?1u:0u);
    if(!gravity || !m->stable || m->zone!=zone ||
       norm2(x-m->ax,y-m->ay,z-m->az)>sq(105)) {
        m->zone=zone;
        m->stable=gravity;
        m->ax=x; m->ay=y; m->az=z; m->settled=t;
    }
    uint32_t held=t-m->settled;
    uint32_t events=0;
    bool down=z< -740 && lateral<sq(590);
    if(down!=m->down) { m->down=down; m->flipped=t; }
    if(down && !m->muted && t-m->flipped>=MUTE_MS) {
        m->muted=true; m->on_table=m->armed=false;
        m->taps=m->peaks=0; m->impact=false;
        return MOTION_MUTE;
    }
    if(m->muted) {
        if(z<240 || !gravity || held<RELEASE_MS) return 0;
        m->muted=false; m->quiet=t;
        events|=MOTION_UNMUTE;
    }

    if(m->on_table && (z<790 || lateral>sq(320))) {
        m->on_table=false;
        m->departing=true; m->departed=t;
    }
    if(m->departing && t-m->departed>LIFT_TIMEOUT) m->armed=false;

    if(m->blocked && t-m->blocked_at>=COOLDOWN) m->blocked=false;
    if(!m->blocked && !down) {
        if(shaking(m,t,dx,dy,dz)) events|=MOTION_SHAKE;
        else if(m->gz>180 && double_tap(m,t,dx,dy,dz)) events|=MOTION_DOUBLE;
        if(events&(MOTION_DOUBLE|MOTION_SHAKE)) {
            m->blocked=true; m->blocked_at=t;
            m->taps=m->peaks=0; m->impact=false; m->armed=false;
            return events;
        }
    }
    if(tilted && held>=125) m->inclined=true;
    if(tilted && held>=SETTLE_LIFT && m->armed && !m->blocked) {
        m->armed=false;
        events|=MOTION_LIFT;
    }
    if(flat && held>=SETTLE_TABLE) {
        if(m->inclined && !m->on_table) events|=MOTION_TABLE;
        m->on_table=true;
        m->armed=!m->blocked;
        m->inclined=m->departing=false;
    }
    return events;
}

/* Interpolate along a quarter circle using the half-angle parameter.
 * Keeping |g| constant avoids artificial free fall while turning over. */
static void arc(int k,int *sin_mg,int *cos_mg) {
    int den=1000000+sq(k);
    *sin_mg=2000000*k/den;
    *cos_mg=1000*(1000000-sq(k))/den;
}
static int ramp(uint32_t t,uint32_t start,uint32_t duration) {
    return t<=start?0:t>=start+duration?1000:(int)((t-start)*1000/duration);
}
void motion175_demo(int which,uint32_t t,int *x,int *y,int *z) {
    *x=*y=0; *z=1000;
    switch(which) {
    case DEMO_LIFT:
        arc(ramp(t,540,435)/2,y,z);
        break;
    case DEMO_LEFT: case DEMO_RIGHT:
        arc(ramp(t,120,400)/4,x,z);
        if(which==DEMO_LEFT) *x=-*x;
        break;
    case DEMO_SHAKE:
        if(t>=205 && t<865) {
            int u=(int)((t-205)%220);
            int a=u<55?u:u<165?110-u:u-220;
            *x=a*30;
        }
        break;
    case DEMO_DOWN: case DEMO_UP: {
        int k=ramp(t,which==DEMO_DOWN?100:30,620);
        arc(2*(k<=500?k:1000-k),y,z);
        if((k>500)!=(which==DEMO_UP)) *z=-*z;
        break;
    }
    case DEMO_TABLE:
        arc((1000-ramp(t,210,520))/2,y,z);
        break;
    case DEMO_DOUBLE:
        for(uint32_t start=220;start<=460;start+=240) {
            if(t-start<18) *z=2080;
            else if(t-start<34) *z=570;
        }
        break;
    default:
        break;
    }
}
