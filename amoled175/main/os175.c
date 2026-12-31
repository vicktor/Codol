/* Còdol OS 0.2. Pure state transitions, independent of ESP-IDF and of BLE.
 * Clocks use UTC seconds. UI lifetimes and touch timing use unsigned ms. */
#include "os175.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SIDE=480, DOUBLE_MS=260, MIN_EPOCH=1704067200, MAX_SECONDS=86400 };
static int clamp(int n,int lo,int hi) { return n<lo?lo:n>hi?hi:n; }
static int dist(int x,int y,int u,int v) { return abs(x-u)+abs(y-v); }

void os175_touch_reset(os175_touch_t *s,uint32_t now) {
    *s=(os175_touch_t){.blocked=true,.idle=now};
}
enum os_gesture175 os175_touch(os175_touch_t *s,bool active,int x,int y,uint32_t now) {
    if(s->blocked) {
        if(active) s->idle=now;
        if(!active && now-s->idle>=120) s->blocked=false;
        return OS_NO_GESTURE;
    }
    if(active && (x<0 || y<0 || x>=SIDE || y>=SIDE)) {
        os175_touch_reset(s,now);
        return OS_NO_GESTURE;
    }
    if(!s->held && s->pending && now-s->release>=DOUBLE_MS) {
        s->pending=false;
        return OS_TAP;
    }
    if(active) {
        if(!s->held) {
            s->down=now;
            s->held=true;
            s->first_x=s->last_x=x;
            s->first_y=s->last_y=y;
            s->travel=0;
        }
        int delta=dist(x,y,s->last_x,s->last_y);
        if(delta>=7) {
            s->travel=clamp(s->travel+delta,0,5000);
            s->last_x=x;
            s->last_y=y;
        }
        return OS_NO_GESTURE;
    }
    if(!s->held) return OS_NO_GESTURE;
    s->held=false;
    uint32_t duration=now-s->down;
    if(duration<15) return OS_NO_GESTURE;
    bool twice=s->pending && s->down-s->release<DOUBLE_MS &&
               dist(s->first_x,s->first_y,s->x,s->y)<=70;
    s->pending=false;
    s->x=s->first_x;
    s->y=s->first_y;
    int dx=s->last_x-s->x,dy=s->last_y-s->y;
    if(duration>=220 && s->travel>160 && s->travel>2*(abs(dx)+abs(dy))+60)
        return OS_PET;
    if(abs(dx)>=72 || abs(dy)>=72)
        return abs(dx)>abs(dy)?(dx<0?OS_LEFT:OS_RIGHT):(dy<0?OS_UP:OS_DOWN);
    /* A dragged touch can never request enrollment or profile deletion. */
    if(abs(dx)+abs(dy)>44 || s->travel>140) return OS_NO_GESTURE;
    if(duration>=6500) return OS_CLEAR;
    if(duration>=1800) return OS_HOLD;
    if(s->immediate) return OS_TAP;
    if(twice) return OS_DOUBLE;
    s->release=now;
    s->pending=true;
    return OS_NO_GESTURE;
}

static void open_page(os175_t *o,enum os_page175 page,uint32_t now) {
    o->page=page;
    o->show_pet=false;
    o->slide=0;
    o->since=now;
}
void os175_home(os175_t *o) { open_page(o,OS_HOME,0); }
bool os175_visible(const os175_t *o) {
    return o->page!=OS_HOME || (o->usb && !o->show_pet && o->saved.desk>=1 && o->saved.desk<=5);
}
static uint32_t day_of(uint32_t epoch,int quarters) {
    return (uint32_t)(((int64_t)epoch+quarters*900)/86400);
}
/* The AMOLED retains a complete frame. Keep polling the view queue for
 * input, but skip a 466x466 QSPI transfer while nothing visible changes.
 * The revision tracks state-machine mutations, including text replacement.
 * Power, BLE and settings may also change directly in the main loop. */
bool os175_redraw(os175_cache_t *c,const os175_t *o,uint32_t now) {
    bool desktop=o->page==OS_HOME;
    bool animate=o->page==OS_DIAG || (desktop && o->saved.desk==2 && o->sky_valid);
    uint32_t stamp=0;
    if(desktop || o->page==OS_CLOCK || o->page==OS_TIMER || o->page==OS_POMODORO)
        stamp=o->epoch;
    else if(o->page==OS_CALENDAR) stamp=day_of(o->epoch,o->saved.local_q);
    else if(o->page==OS_INBOX) stamp=now-o->notice_at>=10000u;
    uint16_t flags=(uint16_t)(o->usb | o->linked<<1 | o->muted<<2 | o->online<<3 |
        o->charging<<4 | o->sky_valid<<5 | o->can_reply<<6 | o->show_pet<<7 |
        (o->epoch>=MIN_EPOCH)<<8);
    if(!animate && c->valid && c->revision==o->revision && c->stamp==stamp &&
       c->page==o->page && c->menu==o->menu && c->slide==o->slide && c->slot==o->slot &&
       c->flags==flags && c->battery==o->battery && c->brightness==o->brightness &&
       c->volume==o->volume && c->temp==o->sky.temp && c->humidity==o->sky.humidity &&
       c->saved.desk==o->saved.desk && c->saved.face==o->saved.face &&
       c->saved.alarm_minute==o->saved.alarm_minute && c->saved.alarm_on==o->saved.alarm_on &&
       c->saved.local_q==o->saved.local_q && c->saved.second_q==o->saved.second_q) return false;
    *c=(os175_cache_t){.valid=true,.revision=o->revision,.stamp=stamp,.page=o->page,
        .menu=o->menu,.slide=o->slide,.slot=o->slot,.flags=flags,.battery=o->battery,
        .brightness=o->brightness,.volume=o->volume,.temp=o->sky.temp,
        .humidity=o->sky.humidity,.saved=o->saved};
    return true;
}
void os175_load(os175_t *o,os175_saved_t saved,os175_timers_t timers) {
    *o=(os175_t){.timers=timers,.battery=-1,.minutes={5,10}};
    if(saved.desk>5 || saved.face>2 || saved.alarm_on>1 || saved.alarm_minute>1439 ||
       saved.local_q < -48 || saved.local_q>56 || saved.second_q < -48 || saved.second_q>56)
        return;
    o->saved=saved;
}
void os175_forget(os175_t *o) {
    o->revision++;
    memset(o->text,0,sizeof o->text);
    memset(o->note,0,sizeof o->note);
    memset(o->notice,0,sizeof o->notice);
    o->task_done=0;
    o->notice_at=0;
    o->can_reply=false;
}
static void copy_text(char *dst,size_t cap,const char *src,size_t n) {
    size_t i=0;
    for(size_t j=0;src && j<n && i+1<cap && src[j];j++) {
        unsigned c=(unsigned char)src[j];
        if(c==0xc3 && j+1<n) {
            unsigned k=(unsigned char)src[j+1];
            if(k>=128 && k<=191) {
                /* Latin-1 accents in Spanish and Catalan. */
                c=(unsigned char)"AAAAAAACEEEEIIIIDNOOOOOXOUUUUY  "[k&31];
                j++;
            }
        }
        if(c>=128 && c<192) continue;
        if(c>='a' && c<='z') c=c-'a'+'A';
        dst[i++]=(char)(c>=32 && c<=126?c:' ');
    }
    dst[i]=0;
}
void os175_line(os175_t *o,uint8_t kind,const char *s,size_t n) {
    o->revision++;
    if(kind==OS_LINE_DICTATED) {
        memset(o->note,0,sizeof o->note);
        copy_text(o->note,sizeof o->note,s,n);
        o->slide=0;
        return;
    }
    if(kind==0 || kind>12) return;
    unsigned app=(kind-1)%4,row=(kind-1)/4;
    if(!row) {
        memset(o->text[app],0,sizeof o->text[app]);
        if(app==0) memset(o->note,0,sizeof o->note);
        if(app==1) o->task_done=0;
    }
    char *line=o->text[app][row];
    memset(line,0,OS_LETTERS+1);
    copy_text(line,OS_LETTERS+1,s,n);
    size_t length=strlen(line);
    while(length && line[length-1]==' ') line[--length]=0;
}
void os175_notice(os175_t *o,const char *notice108,uint32_t now) {
    o->revision++;
    memset(o->notice,0,sizeof o->notice);
    copy_text(o->notice,sizeof o->notice,notice108,NOTICE175_LEN);
    o->notice_at=now;
    o->can_reply=false; /* A previous reply grant cannot authorize a replacement. */
}
static unsigned minute_of(uint32_t epoch,int quarters) {
    return (unsigned)((((int64_t)epoch+quarters*900)/60+1440)%1440);
}
static bool alarm_due(const os175_saved_t *s,const os175_timers_t *t,uint32_t epoch) {
    return epoch>=MIN_EPOCH && s->alarm_on && s->alarm_minute==minute_of(epoch,s->local_q)
        && t->last_alarm_day!=day_of(epoch,s->local_q);
}
bool os175_due(const os175_saved_t *s,const os175_timers_t *t,uint32_t epoch) {
    if(alarm_due(s,t,epoch) || (t->snooze && t->snooze<=epoch)) return true;
    for(unsigned i=0;i<OS_TIMER_SLOTS;i++)
        if(t->deadline[i] && t->deadline[i]<=epoch) return true;
    return false;
}
/* Elapsed seconds are derived only when shown or paused. A running
 * stopwatch never arms a deep-sleep alarm or keeps the display awake. */
static uint32_t elapsed_seconds(const os175_timers_t *t,uint32_t epoch) {
    if(!t->watch_running || t->watch_start>epoch) return t->watch_elapsed;
    uint32_t add=epoch-t->watch_start;
    return UINT32_MAX-t->watch_elapsed<add?UINT32_MAX:t->watch_elapsed+add;
}
void os175_set_time(os175_t *o,uint32_t old_epoch,uint32_t new_epoch) {
    o->revision++;
    /* Clock synchronization must not consume or extend relative timers. */
    for(unsigned i=0;i<=OS_TIMER_SLOTS;i++) {
        uint32_t *target=i==OS_TIMER_SLOTS?&o->timers.snooze:&o->timers.deadline[i];
        if(!*target) continue;
        uint32_t left=*target>old_epoch?*target-old_epoch:0;
        *target=left>UINT32_MAX-new_epoch?UINT32_MAX:new_epoch+left;
    }
    if(o->timers.watch_running) {
        o->timers.watch_elapsed=elapsed_seconds(&o->timers,old_epoch);
        o->timers.watch_start=new_epoch;
    }
    o->epoch=new_epoch;
}
enum os_action175 os175_tick(os175_t *o,uint32_t now,uint32_t epoch) {
    o->epoch=epoch;
    if(o->show_pet && (!o->usb || now-o->since>=15000u)) o->show_pet=false;
    if(o->notice[0] && (!o->linked || now-o->notice_at>=10000u)) os175_notice(o,NULL,now);
    if(o->page!=OS_HOME && now-o->since>=(o->usb?40000u:8000u)) os175_home(o);
    if(!os175_due(&o->saved,&o->timers,epoch)) return OS_NONE;
    unsigned mask=0;
    if(o->timers.snooze && o->timers.snooze<=epoch) {
        mask|=8;
        o->timers.snooze=0;
    }
    if(alarm_due(&o->saved,&o->timers,epoch)) {
        mask|=8;
        o->timers.last_alarm_day=day_of(epoch,o->saved.local_q);
    }
    for(unsigned i=0;i<OS_TIMER_SLOTS;i++) {
        if(!o->timers.deadline[i] || o->timers.deadline[i]>epoch) continue;
        mask|=1u<<i;
        o->timers.deadline[i]=0;
        /* Require a tap to start the next interval. No unattended loop. */
        if(i==2) o->timers.resting=!o->timers.resting;
    }
    o->ring=(uint8_t)mask;
    o->revision++;
    open_page(o,OS_RING,now);
    return OS_TONE;
}
static bool start_timer(os175_t *o,unsigned slot,uint32_t seconds) {
    if(slot>=OS_TIMER_SLOTS || !seconds || seconds>MAX_SECONDS ||
       seconds>UINT32_MAX-o->epoch) return false;
    o->timers.paused[slot]=0;
    o->timers.deadline[slot]=o->epoch+seconds;
    return true;
}
enum os_action175 os175_action(os175_t *o,uint8_t action,uint32_t value,uint32_t now) {
    o->revision++;
    switch(action) {
        case 1:
            if(start_timer(o,0,value)) {
                o->slot=0;
                open_page(o,OS_TIMER,now);
            }
            break;
        case 2:
            if(start_timer(o,2,value?value:1500)) {
                o->timers.resting=false;
                open_page(o,OS_POMODORO,now);
            }
            break;
        case 3:
            if(value>1439) break;
            o->timers.snooze=0;
            if(!o->saved.alarm_on || value!=o->saved.alarm_minute) o->timers.last_alarm_day=0;
            o->saved.alarm_minute=(uint16_t)value;
            o->saved.alarm_on=1;
            open_page(o,OS_ALARM,now);
            return OS_SAVE;
        case 4:
            if(value<OS_TIMER_SLOTS) {
                o->timers.deadline[value]=0;
                o->timers.paused[value]=0;
                if(value==2) o->timers.resting=false;
            }
            break;
        case 5: o->saved.alarm_on=0; o->timers.snooze=0; return OS_SAVE;
        case 6: return OS_TRAIN;
        case 7: open_page(o,OS_DIAG,now); break;
        case 8: return OS_WIFI;
        default: break;
    }
    return OS_NONE;
}

/* Menu cells and hit testing deliberately share spacing. All coordinates
 * refer to the unscaled RGB565 canvas, including on the 466px panel. */
static const enum os_page175 menu_pages[3][6]={
    {OS_CLOCK,OS_ALARM,OS_TIMER,OS_POMODORO,OS_CALC,OS_CALENDAR},
    {OS_FORECAST,OS_INBOX,OS_NOTES,OS_TASKS,OS_MUSIC,OS_LOCATE},
    {OS_DESK,OS_CONTROL,OS_POWER,OS_DIAG,OS_HOME,OS_HOME}
};
static const char *const titles[OS_PAGES]={
    "PELUSA","APPS","CONTROL","RELOJ","TEMPORIZADOR","ALARMA","POMODORO",
    "CALCULADORA","AGENDA","NOTAS","TAREAS","TIEMPO","AVISOS",
    "MUSICA","MI MOVIL","BATERIA","DIAGNOSTICO","SOBREMESA","AVISO"
};
static const char *const desk_names[]={"PELUSA","RELOJ","AMBIENTE","TRABAJO","INFORMACION","NOCHE"};
static int cell_at(int x,int y) {
    for(int i=0;i<6;i++) if(abs(x-(154+i%2*172))<=79 && abs(y-(143+i/2*96))<=41) return i;
    return -1;
}
static bool inside(int x,int y,int cx,int cy,int w,int h) {
    return abs(x-cx)<=w/2 && abs(y-cy)<=h/2;
}
static uint8_t cycle(unsigned v,int direction,unsigned count) {
    return (uint8_t)((v+(direction<0?count-1u:1u))%count);
}
static unsigned slides(const os175_t *o) {
    switch(o->page) {
        case OS_DIAG: return 7;
        case OS_NOTES: return o->note[0]?(unsigned)((strlen(o->note)+71)/72):1;
        case OS_CALENDAR: return 2;
        default: return 1;
    }
}
static enum os_action175 step(os175_t *o,int direction,uint32_t now) {
    switch(o->page) {
        case OS_MENU: o->menu=cycle(o->menu,direction,3); break;
        case OS_CLOCK: o->saved.face=cycle(o->saved.face,direction,3); return OS_SAVE;
        case OS_TIMER: o->slot=cycle(o->slot,direction,3); break;
        default:
            if(slides(o)>1) o->slide=cycle(o->slide,direction,slides(o));
            else open_page(o,OS_MENU,now);
            break;
    }
    return OS_NONE;
}

/* Signed fixed point with three fractional digits. All intermediate
 * products use 64 bits. Range and divide-by-zero errors need a reset. */
enum { UNIT=1000, CALC_MAX=999999999 };
static const char *const keys[20]={
    "C","DEL","%","/","7","8","9","x","4","5","6","-","1","2","3","+","+/-","0",".","="
};
static void result(os175_t *o,int64_t n) {
    if(n < -CALC_MAX || n>CALC_MAX) { o->calc_error=true; return; }
    o->number=(int32_t)n;
}
static void calc_key(os175_t *o,int k) {
    if(k==0) {
        o->calc_error=false;
        o->decimals=0;
        o->op=0;
        o->number=o->operand=0;
        o->new_entry=false;
        return;
    }
    if(o->calc_error) return;
    char c=keys[k][0];
    if(k==16) { o->number=-o->number; return; }
    if(c=='%') { result(o,o->number/100); o->new_entry=!o->op; o->decimals=0; return; }
    if(c=='D') {
        if(o->new_entry) { o->new_entry=false; o->number=0; }
        if(o->decimals) {
            unsigned d=o->decimals--;
            int unit=d==4?10:d==3?100:1000;
            o->number=o->number/unit*unit;
        } else o->number=o->number/10000*1000;
        return;
    }
    if(c=='.' || (c>='0' && c<='9')) {
        if(o->new_entry) { o->new_entry=false; o->number=0; o->decimals=0; }
        if(c=='.') {
            if(!o->decimals) o->decimals=1;
            return;
        }
        int digit=(o->number<0?-1:1)*(c-'0');
        if(!o->decimals) result(o,(int64_t)o->number*10+digit*UNIT);
        else if(o->decimals<=3) {
            int scale=o->decimals==1?100:o->decimals==2?10:1;
            result(o,o->number+digit*scale);
            o->decimals++;
        }
        return;
    }
    if(o->op && !o->new_entry) {
        int64_t a=o->operand,b=o->number;
        switch(o->op) {
            case '+': result(o,a+b); break;
            case '-': result(o,a-b); break;
            case 'x': result(o,a*b/UNIT); break;
            case '/':
                if(!b) o->calc_error=true;
                else result(o,a*UNIT/b);
                break;
            default: break;
        }
    }
    o->operand=o->number;
    o->op=c=='='?0:c;
    o->new_entry=true;
    o->decimals=0;
}
static enum os_action175 controls(os175_t *o,int x,int y,uint32_t now) {
    if(inside(x,y,240,133,296,54) || inside(x,y,240,216,296,54)) {
        int level=clamp(((x-102)*100+138)/276,0,100);
        if(y<173) o->brightness=clamp(level,5,100);
        else o->volume=level;
        return OS_PREFS;
    }
    if(inside(x,y,149,287,156,58)) return OS_MUTE;
    if(inside(x,y,331,287,156,58)) return OS_LINK;
    if(inside(x,y,160,358,146,56)) return OS_WIFI;
    if(inside(x,y,320,358,146,56)) open_page(o,OS_DESK,now);
    return OS_NONE;
}
static enum os_action175 timers(os175_t *o,int x,int y) {
    if(o->page==OS_TIMER && o->slot==2) {
        os175_timers_t *t=&o->timers;
        if(inside(x,y,240,270,218,58)) {
            t->watch_elapsed=elapsed_seconds(t,o->epoch);
            t->watch_running=!t->watch_running;
            t->watch_start=o->epoch;
        } else if(inside(x,y,240,351,246,68)) {
            t->watch_running=false;
            t->watch_start=0;
            t->watch_elapsed=0;
        }
        return OS_NONE;
    }
    unsigned slot=o->page==OS_TIMER?o->slot:2;
    if(slot>=OS_TIMER_SLOTS) return OS_NONE;
    bool running=o->timers.deadline[slot]!=0;
    bool paused=o->timers.paused[slot]!=0;
    if((running || paused) && inside(x,y,240,270,218,58)) {
        if(paused) start_timer(o,slot,o->timers.paused[slot]);
        else if(o->timers.deadline[slot]>o->epoch) {
            o->timers.paused[slot]=o->timers.deadline[slot]-o->epoch;
            o->timers.deadline[slot]=0;
        }
        return OS_NONE;
    }
    if(slot!=2 && !running && !paused && y>=236 && y<=304) {
        int change=inside(x,y,130,270,80,68)?-1:inside(x,y,350,270,80,68)?1:0;
        if(!change && inside(x,y,240,270,112,68)) change=5;
        o->minutes[slot]=(uint16_t)clamp(o->minutes[slot]+change,1,599);
    }
    if(inside(x,y,240,351,246,68)) {
        if(running || paused) {
            o->timers.deadline[slot]=0;
            o->timers.paused[slot]=0;
            if(slot==2) o->timers.resting=false;
        } else {
            unsigned seconds=slot==2?(o->timers.resting?300u:1500u):o->minutes[slot]*60u;
            start_timer(o,slot,seconds);
        }
    }
    return OS_NONE;
}
static enum os_action175 alarm(os175_t *o,int x,int y) {
    int t=o->saved.alarm_minute;
    if(inside(x,y,240,350,236,64)) o->saved.alarm_on=!o->saved.alarm_on;
    else if(inside(x,y,175,134,106,58)) t+=60;
    else if(inside(x,y,305,134,106,58)) t=t/60*60+(t+1)%60;
    else if(inside(x,y,175,267,106,58)) t-=60;
    else if(inside(x,y,305,267,106,58)) t=t/60*60+(t+59)%60;
    else return OS_NONE;
    o->timers.snooze=0;
    o->timers.last_alarm_day=0;
    o->saved.alarm_minute=(uint16_t)((t+1440)%1440);
    return OS_SAVE;
}
static bool can_dictate(const os175_t *o) {
    return o->usb && o->linked && o->online && !o->muted;
}
enum os_action175 os175_input(os175_t *o,enum os_gesture175 g,int x,int y,uint32_t now) {
    if(g==OS_NO_GESTURE) return OS_NONE;
    o->revision++;
    o->since=now;
    if(g==OS_DOUBLE) {
        open_page(o,OS_HOME,now);
        o->show_pet=true;
        return OS_NONE;
    }
    if(o->page==OS_RING) {
        if(g==OS_TAP && (o->ring&8) && o->saved.alarm_on && inside(x,y,240,333,250,66)) {
            if(UINT32_MAX-o->epoch>=300) o->timers.snooze=o->epoch+300;
            os175_home(o);
        } else if(g==OS_TAP && (o->ring&4) && inside(x,y,240,333,250,66)) {
            start_timer(o,2,o->timers.resting?300u:1500u);
            open_page(o,OS_POMODORO,now);
        } else os175_home(o);
        return OS_NONE;
    }
    if(o->page==OS_HOME) {
        switch(g) {
            case OS_UP: open_page(o,OS_MENU,now); o->menu=0; break;
            case OS_DOWN: open_page(o,OS_CONTROL,now); break;
            case OS_LEFT: return OS_WEATHER;
            case OS_RIGHT: open_page(o,OS_INBOX,now); break;
            case OS_TAP: return OS_TALK;
            case OS_PET: return OS_PETTED;
            case OS_HOLD: return OS_TRAIN;
            default: break;
        }
        return OS_NONE;
    }
    if(g==OS_DOWN || g==OS_HOLD) { os175_home(o); return OS_NONE; }
    if(g==OS_UP) { open_page(o,OS_MENU,now); return OS_NONE; }
    if(g==OS_LEFT || g==OS_RIGHT) return step(o,g==OS_LEFT?1:-1,now);
    if(g!=OS_TAP || x<0 || y<0 || x>=SIDE || y>=SIDE) return OS_NONE;
    if(y<86) {
        if(o->page==OS_MENU) os175_home(o);
        else open_page(o,OS_MENU,now);
        return OS_NONE;
    }
    int cell=cell_at(x,y);
    switch(o->page) {
        case OS_MENU:
            if(cell<0) { if(y>=390) return step(o,x<240?-1:1,now); break; }
            if(o->menu==2 && cell>=4) return cell==4?OS_TRAIN:OS_SUMMARY;
            open_page(o,menu_pages[o->menu%3][cell],now);
            break;
        case OS_DESK:
            if(cell>=0) {
                o->saved.desk=(uint8_t)cell;
                os175_home(o);
                return OS_SAVE;
            }
            break;
        case OS_CLOCK: return step(o,1,now);
        case OS_CONTROL: return controls(o,x,y,now);
        case OS_TIMER: case OS_POMODORO:
            if(o->page==OS_TIMER && y<=152) return step(o,1,now);
            return timers(o,x,y);
        case OS_ALARM: return alarm(o,x,y);
        case OS_CALC:
            for(int i=0;i<20;i++) if(inside(x,y,132+i%4*72,143+i/4*56,66,50)) calc_key(o,i);
            break;
        case OS_FORECAST:
            if(inside(x,y,240,342,250,64)) return OS_WEATHER;
            break;
        case OS_NOTES:
            if(inside(x,y,240,342,250,64)) return can_dictate(o)?OS_DICTATE:OS_NONE;
            if(slides(o)>1) return step(o,1,now);
            break;
        case OS_TASKS:
            if(o->linked) for(int i=0;i<3;i++) {
                if(o->text[1][i][0] && inside(x,y,240,160+i*78,380,66)) {
                    o->task_done^=(uint8_t)(1u<<i);
                    o->slide=(uint8_t)i;
                    return OS_TASK;
                }
            }
            break;
        case OS_INBOX:
            if(can_dictate(o) && o->can_reply && o->notice[0] && now-o->notice_at<10000u &&
               inside(x,y,240,368,250,56)) return OS_REPLY;
            break;
        case OS_MUSIC:
            if(o->linked && y>=194 && y<=290) {
                if(inside(x,y,109,242,100,96)) return OS_PREV;
                if(inside(x,y,240,242,128,96)) return OS_PLAY;
                if(inside(x,y,371,242,100,96)) return OS_NEXT;
            }
            break;
        case OS_LOCATE:
            if(o->linked && inside(x,y,240,300,244,72)) return OS_FIND;
            break;
        case OS_CALENDAR:
            if(inside(x,y,240,361,244,56)) return OS_SUMMARY;
            return step(o,1,now);
        case OS_DIAG:
            if(o->slide==3 && inside(x,y,240,345,248,62)) return OS_TONE;
            return step(o,y>=390 && x<240?-1:1,now);
        default: break;
    }
    return OS_NONE;
}

/* Bounded primitives for the round AMOLED. Fixed-point hands, no floating
 * point, scratch image, LVGL arena or additional framebuffer. */
enum { BLACK=0x0000, INK=0x0863, SLATE=0x10e6, BLUE=0x1a4a, LIGHT=0xe73e,
       WHITE=0xf7df, MINT=0x7f59, AMBER=0xfe91, ROSE=0xfbea, LILAC=0xc55f, DIM=0x8cf5 };
typedef struct { uint16_t *p; int dx,dy; } canvas;
static void box(canvas a,int x,int y,int w,int h,uint16_t c) {
    x+=a.dx; y+=a.dy;
    int x0=clamp(x,0,SIDE),x1=clamp(x+w,0,SIDE);
    int end=clamp(y+h,0,SIDE);
    for(int row=clamp(y,0,SIDE);row<end;row++)
        for(int col=x0;col<x1;col++) a.p[row*SIDE+col]=c;
}
static void dot(canvas a,int x,int y,int r,uint16_t c) {
    int w=r;
    for(int i=0;i<=r;i++) {
        while(w*w+i*i>r*r) w--;
        box(a,x-w,y+i,2*w+1,1,c);
        if(i) box(a,x-w,y-i,2*w+1,1,c);
    }
}
static void panel(canvas a,int cx,int cy,int w,int h,uint16_t c) {
    int r=h<32?h/2-1:16;
    int x=cx-w/2,y=cy-h/2;
    box(a,x,y+r,w,h-2*r,c);
    int t=0;
    for(int i=0;i<r;i++) {
        while((r-t)*(r-t)+i*i>r*r) t++;
        box(a,x+t,y+r-1-i,w-2*t,1,c);
        box(a,x+t,y+h-r+i,w-2*t,1,c);
    }
}
static const uint8_t *glyph(char ch) {
    static const char symbols[]="ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,-:?!/@+%*<>=x";
    static const uint8_t columns[][5]={
      {126,9,9,9,126},{127,73,73,73,54},{62,65,65,65,34},{127,65,65,34,28},
      {127,73,73,73,65},{127,9,9,9,1},{62,65,65,81,114},{127,8,8,8,127},
      {65,65,127,65,65},{32,64,65,63,1},{127,8,20,34,65},{127,64,64,64,64},
      {127,2,12,2,127},{127,4,8,16,127},{62,65,65,65,62},{127,9,9,9,6},
      {62,65,81,33,94},{127,9,25,41,70},{38,73,73,73,50},{1,1,127,1,1},
      {63,64,64,64,63},{31,32,64,32,31},{63,64,56,64,63},{99,20,8,20,99},
      {3,4,120,4,3},{97,81,73,69,67},
      {62,65,65,65,62},{0,66,127,64,0},{66,97,81,73,70},{33,65,69,75,49},
      {24,20,18,127,16},{39,69,69,69,57},{60,74,73,73,48},{1,113,9,5,3},
      {54,73,73,73,54},{6,73,73,41,30},{0,96,96,0,0},{0,64,48,0,0},
      {8,8,8,8,8},{0,54,54,0,0},{2,1,81,9,6},{0,0,95,0,0},
      {64,48,8,6,1},{62,65,93,85,30},{8,8,62,8,8},{99,19,8,100,99},{6,9,9,6,0},
      {8,20,34,65,0},{0,65,34,20,8},{20,20,20,20,20},{68,40,16,40,68}
    };
    _Static_assert(sizeof columns/5==sizeof symbols-1,"font count");
    const char *found=ch?strchr(symbols,ch):NULL;
    return found?columns[found-symbols]:NULL;
}
static void text(canvas a,int cx,int cy,const char *s,int scale,uint16_t c) {
    while(*s==' ') s++;
    int n=(int)strlen(s);
    while(n && s[n-1]==' ') n--;
    if(!n || n>38) return;
    /* Reduce long captions at the curved ends, never write beyond the frame. */
    int reach=abs(cy-240)+4*scale+6;
    while(scale>1 && (n*3*scale)*(n*3*scale)+reach*reach>=240*240) scale--;
    int x0=cx-(n*6-1)*scale/2, y0=cy-7*scale/2;
    for(int i=0;i<n;i++) {
        const uint8_t *g=glyph(s[i]);
        if(!g) continue;
        for(int x=0;x<5;x++) for(int y=0;y<7;y++) if(g[x]&(1<<y))
            box(a,x0+(i*6+x)*scale,y0+y*scale,scale,scale,c);
    }
}
static void label(canvas a,int cy,const char *s,int k,uint16_t c) {
    text(a,240,cy,s,k,c);
}
static void button(canvas a,int cx,int cy,int w,int h,const char *s,bool active) {
    panel(a,cx,cy,w,h,active?MINT:BLUE);
    int k=(int)strlen(s)*18<=w-14?3:2;
    text(a,cx,cy,s,k,active?INK:WHITE);
}
static void hint(canvas a,const char *s) { label(a,414,s,2,DIM); }
static void level(canvas a,int cy,int n,uint16_t color) {
    n=clamp(n,0,100);
    panel(a,240,cy,294,18,BLUE);
    box(a,102,cy-5,n*276/100,10,color);
    dot(a,102+n*276/100,cy,11,color);
}
/* Each icon has its own 13 x 11 grid. The same geometry is reused across
 * the launcher and the desktop picker without storing full-size sprites. */
static void icon(canvas a,int x,int y,int id,uint16_t fg,uint16_t bg) {
    static const char *const paths[]={
        /* Pairs of base-13 coordinates, separated by a space for each stroke. */
        "626586",                            /* clock */
        "626596 0220 a0c2 382a 98aa",         /* alarm */
        "10b0 1aba 202365272a a0a365a7aa 4383 49678a", /* timer */
        "6160 31636392 6344 6384",              /* pomodoro */
        "101aba b0ba 10b0 13b3 1636 6686 1939 6989",
        "121aba b2ba 12b2 15b5 4043 8083 4777",
        "2918071736463463829395b5c7b9a929",  /* sun / cloud */
        "1219b9b212 1367b3",                /* envelope */
        "101a7ab6b010 3363 3666 7a76b6",    /* note */
        "123452 7292 183a58 7898",          /* tasks */
        "3932b0b7 32b0",                    /* music */
        "303a9a9030 5868",                  /* phone */
        "1118b8b111 686a 4a8a",          /* desktop */
        "02c2 05c5 08c8 4044 8387 3739",    /* controls */
        "1318a8a313 b5b6 3565 3666",/* battery */
        "0636415a7396c6",                 /* diagnosis */
        "405060808465548440 2427596989a7a4 696a",   /* microphone */
        "1292 15b5 1868",              /* summary */
        "6041221537586a99b7a78563415060"          /* night */
    };
    if(id<0 || (unsigned)id>=sizeof paths/sizeof *paths) return;
    if(id==0 || id==1 || id==3) {
        dot(a,x,y+1,12,fg);
        dot(a,x,y+1,9,bg);
    }
    const char *s=paths[id];
    int oldx=0,oldy=0;
    bool stroke=false;
    while(*s) {
        if(*s==' ') { s++; stroke=false; continue; }
        if(!s[1] || s[1]==' ') break;
        int u=s[0]<'a'?s[0]-'0':s[0]-'a'+10;
        int v=s[1]<'a'?s[1]-'0':s[1]-'a'+10;
        int dx=x+(u-6)*2,dy=y+(v-5)*2;
        if(stroke) {
            int steps=abs(dx-oldx)+abs(dy-oldy);
            for(int i=1;i<=steps;i++)
                dot(a,oldx+(dx-oldx)*i/steps,oldy+(dy-oldy)*i/steps,1,fg);
        }
        dot(a,dx,dy,1,fg);
        stroke=true; oldx=dx; oldy=dy; s+=2;
    }
    if(id==10) { dot(a,x-9,y+8,4,fg); dot(a,x+7,y+4,4,fg); }
}
static void menu_draw(canvas a,const os175_t *o,bool desk) {
    unsigned group=o->menu%3;
    static const uint16_t colors[]={MINT,AMBER,LILAC};
    for(int i=0;i<6;i++) {
        int cx=154+i%2*172,cy=143+i/2*96;
        const char *s=desk?desk_names[i]:titles[menu_pages[group][i]];
        if(!desk && group==2 && i>=4) s=i==4?"ENTRENAR":"RESUMEN";
        uint16_t c=desk && o->saved.desk==i?MINT:SLATE;
        uint16_t fg=c==MINT?INK:WHITE;
        panel(a,cx,cy,158,82,c);
        static const uint8_t desk_icon[]={12,0,6,9,17,18};
        unsigned n=desk?desk_icon[i]:group*6+i;
        icon(a,cx,cy-15,(int)n,c==MINT?INK:colors[(i/2+group)%3],c);
        text(a,cx,cy+15,s,2,fg);
    }
    if(desk) hint(a,"MODO USB");
    else {
        for(int i=0;i<3;i++) dot(a,216+24*i,411,5,(unsigned)i==group?MINT:BLUE);
        text(a,170,411,"<",2,LIGHT);
        text(a,310,411,">",2,LIGHT);
    }
}
static const char *const weekdays[]={"LUN","MAR","MIE","JUE","VIE","SAB","DOM"};
static const char *const months[]={"ENE","FEB","MAR","ABR","MAY","JUN","JUL","AGO","SEP","OCT","NOV","DIC"};
typedef struct { unsigned year,month,date,weekday,length; } calendar;
static bool leap(unsigned y) { return y%4==0 && (y%100!=0 || y%400==0); }
static calendar calendar_of(uint32_t day) {
    static const uint8_t lengths[]={31,28,31,30,31,30,31,31,30,31,30,31};
    calendar c={.year=1970,.weekday=(day+3)%7};
    while(day>=365u+leap(c.year)) { day-=365u+leap(c.year); c.year++; }
    for(unsigned m=0;m<12;m++) {
        c.length=lengths[m]+(m==1 && leap(c.year));
        if(day<c.length) { c.month=m; c.date=day+1; return c; }
        day-=c.length;
    }
    return c;
}
static void clock_text(canvas a,int cy,unsigned minutes,int k,uint16_t color) {
    char buf[12];
    snprintf(buf,sizeof buf,"%02u:%02u",minutes/60%24,minutes%60);
    label(a,cy,buf,k,color);
}
static void calendar_draw(canvas a,const os175_t *o) {
    calendar c=calendar_of(day_of(o->epoch,o->saved.local_q));
    char buf[24];
    snprintf(buf,sizeof buf,"%s %u",months[c.month],c.year);
    label(a,111,buf,3,AMBER);
    for(int i=0;i<7;i++) text(a,108+i*44,148,weekdays[i],2,DIM);
    unsigned offset=(c.weekday+35-(c.date-1))%7;
    for(unsigned i=1;i<=c.length;i++) {
        int idx=(int)(i-1+offset);
        int x=108+44*(idx%7),y=178+27*(idx/7);
        snprintf(buf,sizeof buf,"%u",i);
        if(i==c.date) panel(a,x,y,40,25,MINT);
        text(a,x,y,buf,2,i==c.date?INK:WHITE);
    }
}
static int sine(int index) {
    static const int16_t table[]={0,107,213,316,416,512,602,685,761,828,887,935,974,1002,1018,1024};
    index%=60;
    int x=index%30;
    return table[x>15?30-x:x]*(index>=30?-1:1);
}
static void hand(canvas a,int tick,int from,int to,int thickness,uint16_t color) {
    int dx=sine(tick),dy=-sine(tick+15);
    for(int i=from;i<=to;i++) dot(a,240+i*dx/1024,240+i*dy/1024,thickness,color);
}
static void unsynced(canvas a) {
    label(a,202,"SIN HORA",4,AMBER);
    label(a,255,"SINCRONIZA",3,WHITE);
    label(a,286,"CON ANDROID",3,WHITE);
}
static void date_caption(canvas a,const os175_t *o,int cy,uint16_t color) {
    calendar c=calendar_of(day_of(o->epoch,o->saved.local_q));
    char buf[24];
    snprintf(buf,sizeof buf,"%s %02u %s",weekdays[c.weekday],c.date,months[c.month]);
    label(a,cy,buf,3,color);
}
static void clock_draw(canvas a,const os175_t *o,bool night) {
    if(o->epoch<MIN_EPOCH) { unsynced(a); return; }
    unsigned m=minute_of(o->epoch,o->saved.local_q);
    if(night) {
        clock_text(a,238,m,10,0x6201);
        return;
    }
    if(o->saved.face==1) {
        for(int i=0;i<60;i++)
            hand(a,i,i%5?144:132,147,i%5?1:3,i%5?DIM:MINT);
        hand(a,(int)(m/12),0,74,6,WHITE);
        hand(a,(int)(m%60),0,115,4,WHITE);
        if(o->usb) hand(a,(int)(o->epoch%60),-14,126,1,AMBER);
        dot(a,240,240,8,AMBER);
    } else {
        date_caption(a,o,135,AMBER);
        clock_text(a,220,m,12,WHITE);
        if(o->saved.face==2) {
            char zone[24];
            int q=o->saved.second_q;
            snprintf(zone,sizeof zone,"UTC%c%d:%02d",q<0?'-':'+',abs(q)/4,abs(q)%4*15);
            label(a,307,zone,2,DIM);
            clock_text(a,347,minute_of(o->epoch,q),5,MINT);
        } else {
            level(a,301,(int)(o->epoch%60)*100/59,MINT);
            if(o->saved.alarm_on) clock_text(a,352,o->saved.alarm_minute,3,AMBER);
            else label(a,352,"HORA LOCAL",2,DIM);
        }
    }
}

static void control_draw(canvas a,const os175_t *o) {
    char buf[32];
    snprintf(buf,sizeof buf,"BRILLO %d%%",o->brightness);
    label(a,103,buf,2,DIM);
    level(a,133,o->brightness,AMBER);
    snprintf(buf,sizeof buf,"VOLUMEN %d%%",o->volume);
    label(a,186,buf,2,DIM);
    level(a,216,o->volume,MINT);
    button(a,149,287,156,58,o->muted?"MIC OFF":"MIC ON",!o->muted);
    button(a,331,287,156,58,o->linked?"BLE ON":"BLE OFF",o->linked);
    button(a,160,358,146,56,"WIFI",false);
    button(a,320,358,146,56,"MODO",false);
    hint(a,o->usb?"WIFI ABRE PANEL":"RADIOS CON USB");
}
static void timer_draw(canvas a,const os175_t *o) {
    bool pom=o->page==OS_POMODORO;
    if(!pom && o->slot==2) {
        const os175_timers_t *t=&o->timers;
        unsigned n=(unsigned)elapsed_seconds(t,o->epoch);
        char value[24];
        snprintf(value,sizeof value,"%02u:%02u:%02u",n/3600,n/60%60,n%60);
        label(a,121,"< CRONO >",3,AMBER);
        label(a,196,value,7,WHITE);
        button(a,240,270,218,58,t->watch_running?"PAUSA":n?"REANUDAR":"INICIAR",true);
        button(a,240,351,246,68,"PONER A CERO",false);
        hint(a,"DESLIZA PARA CAMBIAR");
        return;
    }
    unsigned slot=pom?2:o->slot%2;
    uint32_t due=o->timers.deadline[slot];
    uint32_t left=due?(due>o->epoch?due-o->epoch:0):
        (pom?(o->timers.resting?300u:1500u):o->minutes[slot]*60u);
    const char *name=pom?(o->timers.resting?"DESCANSO":"CONCENTRACION"):
        (slot==0?"< 1 / 3 >":"< 2 / 3 >");
    label(a,121,name,3,AMBER);
    char buf[24];
    bool paused=o->timers.paused[slot]!=0;
    unsigned s=(unsigned)(paused?o->timers.paused[slot]:left);
    if(s>=3600) snprintf(buf,sizeof buf,"%02u:%02u:%02u",s/3600,s/60%60,s%60);
    else snprintf(buf,sizeof buf,"%02u:%02u",s/60,s%60);
    label(a,196,buf,s>=3600?7:10,WHITE);
    if(due || paused) button(a,240,270,218,58,paused?"REANUDAR":"PAUSA",false);
    else if(!pom) {
        button(a,130,270,80,68,"-1",false);
        button(a,240,270,112,68,"+5",false);
        button(a,350,270,80,68,"+1",false);
    } else label(a,270,"25 MIN / 5 MIN",3,LIGHT);
    button(a,240,351,246,68,due || paused?"CANCELAR":"INICIAR",!due && !paused);
    hint(a,pom?"TOCA PARA SEGUIR":"DESLIZA PARA CAMBIAR");
}
static void alarm_draw(canvas a,const os175_t *o) {
    for(int col=0;col<2;col++) {
        button(a,175+130*col,134,106,58,"+",false);
        button(a,175+130*col,267,106,58,"-",false);
    }
    clock_text(a,201,o->saved.alarm_minute,8,WHITE);
    button(a,240,350,236,64,o->saved.alarm_on?"DESACTIVAR":"ACTIVAR",!o->saved.alarm_on);
    hint(a,o->epoch>=MIN_EPOCH?"CADA DIA":"FALTA HORA ANDROID");
}
static void calculator_draw(canvas a,const os175_t *o) {
    char buf[32];
    int32_t n=o->number;
    unsigned frac=(unsigned)abs(n)%UNIT;
    unsigned digits=o->decimals?o->decimals-1u:(frac%10?3u:frac%100?2u:frac?1u:0u);
    snprintf(buf,sizeof buf,"%s%d.%03u",n<0?"-":"",abs(n)/UNIT,frac);
    char *end=strchr(buf,'.');
    if(end) end[(!o->decimals && !digits)?0:1+digits]=0;
    label(a,95,o->calc_error?"ERROR":buf,4,o->calc_error?ROSE:WHITE);
    if(o->op) { char op[]={o->op,0}; text(a,97,96,op,3,AMBER); }
    for(int i=0;i<20;i++) button(a,132+i%4*72,143+i/4*56,66,50,keys[i],i==19);
    hint(a,"3 DECIMALES");
}
static void power_draw(canvas a,const os175_t *o) {
    char buf[32];
    if(o->battery>=0 && o->battery<=100) {
        snprintf(buf,sizeof buf,"%d%%",o->battery);
        label(a,155,buf,9,WHITE);
        level(a,225,o->battery,o->battery<15?ROSE:MINT);
    } else label(a,175,"SIN LECTURA",4,AMBER);
    label(a,282,o->charging?"CARGANDO":o->usb?"USB":"BATERIA",3,MINT);
    label(a,331,o->linked?"BLE CONECTADO":"BLE SIN ENLACE",2,LIGHT);
    label(a,365,o->usb?"PANTALLA ACTIVA":"REPOSO AUTOMATICO",2,DIM);
}
static void rows(canvas a,const os175_t *o,int app,int y) {
    if(!o->linked || !o->text[app][0][0]) {
        label(a,y+52,o->linked?"SIN DATOS":"ABRE MI CODOL",3,DIM);
        return;
    }
    for(int i=0;i<OS_LINE_COUNT;i++) {
        if(o->text[app][i][0]) label(a,y+i*50,o->text[app][i],3,i==0?WHITE:LIGHT);
    }
}
static void note_draw(canvas a,const os175_t *o) {
    if(o->note[0]) {
        size_t n=strlen(o->note);
        for(unsigned i=0;i<4;i++) {
            size_t start=(o->slide*4u+i)*18u;
            if(start>=n) break;
            char s[19]={0};
            memcpy(s,o->note+start,n-start>18?18:n-start);
            label(a,137+i*45,s,3,WHITE);
        }
    } else rows(a,o,0,155);
    const char *caption=!o->usb?"CONECTA USB":!o->linked?"VINCULA BLE":
                        o->muted?"MIC OFF":!o->online?"SIN IA":"DICTAR";
    button(a,240,342,250,64,caption,can_dictate(o));
    hint(a,slides(o)>1?"DESLIZA PARA LEER":"NOTA TEMPORAL");
}
static void tasks_draw(canvas a,const os175_t *o) {
    if(!o->linked || !o->text[1][0][0]) { rows(a,o,1,160); return; }
    for(int i=0;i<3;i++) {
        const char *s=o->text[1][i];
        if(!s[0]) continue;
        int y=160+i*78;
        bool done=o->task_done&(1u<<i);
        panel(a,240,y,380,66,done?BLUE:SLATE);
        dot(a,82,y,12,MINT);
        if(!done) dot(a,82,y,9,SLATE);
        text(a,256,y,s,3,done?MINT:WHITE);
    }
    hint(a,"TOCA PARA MARCAR");
}
static void inbox_draw(canvas a,const os175_t *o,uint32_t now) {
    if(!o->linked || !o->notice[0] || now-o->notice_at>=10000u) {
        label(a,209,o->linked?"SIN AVISOS":"ABRE MI CODOL",4,DIM);
        label(a,271,"VISTA PRIVADA",2,MINT);
        return;
    }
    char s[23];
    snprintf(s,sizeof s,"%.14s",o->notice);
    label(a,113,s,3,AMBER);
    snprintf(s,sizeof s,"%.22s",o->notice+14);
    label(a,161,s,3,WHITE);
    for(int i=0;i<4;i++) {
        snprintf(s,sizeof s,"%.18s",o->notice+36+i*18);
        label(a,207+i*37,s,3,LIGHT);
    }
    if(o->can_reply && can_dictate(o)) {
        button(a,240,368,250,56,"DICTAR",true);
        hint(a,"REVISA EN ANDROID");
    }
}
static void music_draw(canvas a,const os175_t *o) {
    label(a,142,o->linked?"ANDROID":"CONECTA ANDROID",3,o->linked?MINT:AMBER);
    button(a,109,242,100,96,"<<",false);
    button(a,240,242,128,96,"PLAY",o->linked);
    button(a,371,242,100,96,">>",false);
    label(a,348,"PLAY / PAUSA",2,DIM);
}
static void ring_draw(canvas a,unsigned mask) {
    label(a,117,"TIEMPO",3,AMBER);
    int y=167;
    static const char *const names[]={"TEMPORIZADOR 1","TEMPORIZADOR 2","POMODORO","ALARMA"};
    for(int i=0;i<4;i++) if(mask&(1u<<i)) {
        label(a,y,names[i],3,WHITE);
        y+=34;
    }
    if(mask&8) button(a,240,333,250,66,"POSPONER 5 MIN",true);
    else if(mask&4) button(a,240,333,250,66,"SIGUIENTE",true);
    hint(a,"TOCA PARA CERRAR");
}
static void metric(canvas a,int line,const char *name,int value,const char *unit) {
    char textbuf[50];
    snprintf(textbuf,sizeof textbuf,"%s %d%s",name,value,unit);
    label(a,159+line*46,textbuf,3,line%2==0?WHITE:LIGHT);
}
static void diag_draw(canvas a,const os175_t *o) {
    const os175_diag_t *d=&o->diag;
    char buf[48];
    static const char *const names[]={"SISTEMA","PANELES RGB","TACTIL E IMU","AUDIO",
                                      "MEMORIA","CONEXION","ACTIVACION"};
    unsigned idx=o->slide%7;
    label(a,106,names[idx],3,AMBER);
    switch(idx) {
        case 0:
            metric(a,0,"ACTIVO",(int)d->uptime_sec," S");
            metric(a,1,"REINICIO",(int)d->reset,"");
            metric(a,2,"DESPERTAR",(int)d->wake,"");
            if(d->temp_valid) {
                snprintf(buf,sizeof buf,"CHIP %s%d.%d*C",d->temp10<0?"-":"",abs(d->temp10)/10,abs(d->temp10)%10);
                label(a,297,buf,3,LIGHT);
            } else label(a,297,"CHIP SIN LECTURA",2,DIM);
            label(a,344,"CODOL OS 0.3",2,MINT);
            break;
        case 1: {
            static const uint16_t colors[]={0xf800,0x07e0,0x001f,0xffff};
            for(int i=0;i<4;i++) box(a,56+i*92,154,92,172,colors[i]);
            label(a,358,"RGB / BLANCO",2,WHITE);
            break;
        }
        case 2:
            snprintf(buf,sizeof buf,"X %d  Y %d",d->x,d->y);
            label(a,159,buf,3,WHITE);
            if(d->imu) {
                snprintf(buf,sizeof buf,"IMU %d / %d",d->tilt_x,d->tilt_y);
                label(a,293,buf,3,WHITE);
                dot(a,240+clamp(d->tilt_x*4,-138,138),229+clamp(d->tilt_y*4,-42,42),10,AMBER);
            } else label(a,293,"SIN IMU",2,DIM);
            if(d->gyro_valid) {
                snprintf(buf,sizeof buf,"GIRO %d %d %d */S",d->gyro_x,d->gyro_y,d->gyro_z);
                label(a,345,buf,2,DIM);
            } else label(a,345,"GIRO INACTIVO",2,DIM);
            if(d->touch) dot(a,clamp(d->x,0,479),clamp(d->y,0,479),14,MINT);
            break;
        case 3:
            label(a,155,o->muted?"MIC APAGADO":"NIVEL DE VOZ",3,WHITE);
            level(a,207,(int)d->energy,MINT);
            snprintf(buf,sizeof buf,"MIC A %u%%   B %u%%",(unsigned)d->mic_a,(unsigned)d->mic_b);
            label(a,249,buf,2,WHITE);
            snprintf(buf,sizeof buf,"FONDO %u",(unsigned)d->noise);
            label(a,283,buf,2,DIM);
            button(a,240,345,248,62,"250 A 2000 HZ",true);
            break;
        case 4:
            metric(a,0,"HEAP",(int)d->heap_kb," KB");
            metric(a,1,"PSRAM",(int)d->psram_kb," KB");
            metric(a,2,"FLASH",(int)d->flash_kb," KB");
            snprintf(buf,sizeof buf,"%u.%u FPS",(unsigned)d->fps10/10,(unsigned)d->fps10%10);
            label(a,297,buf,3,AMBER);
            metric(a,4,"CUADROS",(int)d->frames,"");
            break;
        case 5:
            label(a,161,o->linked?"BLE ACTIVO":"BLE SIN ENLACE",3,WHITE);
            label(a,211,o->online?"IA CONFIGURADA":"ECO LOCAL",3,WHITE);
            metric(a,2,"LATENCIA",(int)d->latency_ms," MS");
            label(a,331,o->usb?"USB":"BATERIA",3,MINT);
            break;
        case 6:
            metric(a,0,"VALOR",(int)d->score,"");
            metric(a,1,"FRASES",(int)d->attempts,"");
            metric(a,2,"ACTIVADAS",(int)d->hits,"");
            level(a,301,(int)d->score,MINT);
            label(a,352,"PUNTUACION LOCAL",2,DIM);
            break;
    }
    snprintf(buf,sizeof buf,"< %u / 7 >",idx+1);
    hint(a,buf);
}

static void desktop(canvas a,const os175_t *o,uint32_t now) {
    unsigned mode=o->saved.desk;
    if(mode==2 && o->sky_valid) {
        phone175_t v={.page=PHONE_SKY,.sky=o->sky};
        companion175_draw(a.p,&v,now);
        return;
    }
    /* Low-amplitude position changes reduce prolonged static elements.
     * Night is intentionally sparse with only a dim, warm time display. */
    a.dx=(int)(now/23000%9)-4;
    a.dy=(int)(now/41000%9)-4;
    char buf[40];
    if(mode==1 || mode==5) {
        clock_draw(a,o,mode==5);
        if(mode!=5 && o->muted) hint(a,"MIC OFF");
        return;
    }
    if(mode==2) {
        label(a,217,"SIN PARTE RECIENTE",3,DIM);
        label(a,265,"ACTUALIZA EN ANDROID",2,MINT);
        return;
    }
    label(a,79,mode==3?"TRABAJO":"HOY",3,MINT);
    if(o->epoch>=MIN_EPOCH) {
        clock_text(a,150,minute_of(o->epoch,o->saved.local_q),8,WHITE);
        date_caption(a,o,214,AMBER);
    } else label(a,157,"SIN HORA",3,AMBER);
    if(mode==3) {
        if(o->timers.deadline[2]>o->epoch) {
            unsigned n=(unsigned)(o->timers.deadline[2]-o->epoch);
            snprintf(buf,sizeof buf,"%s %02u:%02u",o->timers.resting?"DESCANSO":"FOCO",n/60,n%60);
            label(a,284,buf,3,MINT);
        } else if(o->linked && o->text[2][0][0]) label(a,284,o->text[2][0],3,LIGHT);
        else label(a,284,"SIN EVENTOS",3,DIM);
        if(o->linked && o->text[1][0][0]) label(a,334,o->text[1][0],3,LIGHT);
    } else {
        if(o->sky_valid) {
            snprintf(buf,sizeof buf,"%d*C   %u%% HR",o->sky.temp,(unsigned)o->sky.humidity);
            label(a,284,buf,3,MINT);
        } else label(a,284,"SIN PARTE",3,DIM);
        if(o->battery>=0 && o->battery<=100) {
            snprintf(buf,sizeof buf,"BATERIA %d%%",o->battery);
            label(a,333,buf,3,WHITE);
        }
    }
    hint(a,o->muted?"MIC OFF":o->linked?"USB / BLE":"USB");
}

void os175_draw(uint16_t *pixels,const os175_t *o,uint32_t now) {
    canvas a={.p=pixels};
    if(o->page==OS_HOME && os175_visible(o) && o->saved.desk==2 && o->sky_valid) {
        desktop(a,o,now); /* sky fully repaints the existing PSRAM buffer */
        return;
    }
    if(o->usb && o->page==OS_DIAG && o->slide==1) {
        /* Full-field pixel inspection only on USB. A second per color,
         * followed by the normal color bars for orientation. */
        static const uint16_t solid[]={0xf800,0x07e0,0x001f,0xffff,0x0000};
        unsigned sec=(now-o->since)/1000u;
        if(sec>=2 && sec<7) {
            for(int i=0;i<SIDE*SIDE;i++) pixels[i]=solid[sec-2];
            return;
        }
    }
    memset(pixels,0,SIDE*SIDE*sizeof *pixels);
    if(!os175_visible(o) || (unsigned)o->page>=OS_PAGES) return;
    if(o->page==OS_HOME) { desktop(a,o,now); return; }
    label(a,60,titles[o->page],3,MINT);
    switch(o->page) {
        case OS_MENU: menu_draw(a,o,false); break;
        case OS_DESK: menu_draw(a,o,true); break;
        case OS_CONTROL: control_draw(a,o); break;
        case OS_CLOCK:
            clock_draw(a,o,false);
            hint(a,"TOCA PARA CAMBIAR");
            break;
        case OS_TIMER: case OS_POMODORO: timer_draw(a,o); break;
        case OS_ALARM: alarm_draw(a,o); break;
        case OS_CALC: calculator_draw(a,o); break;
        case OS_CALENDAR:
            if(o->slide) rows(a,o,2,154);
            else if(o->epoch>=MIN_EPOCH) calendar_draw(a,o);
            else unsynced(a);
            button(a,240,361,244,56,"RESUMEN",true);
            hint(a,o->slide?"< CALENDARIO":"CITAS >");
            break;
        case OS_FORECAST:
            rows(a,o,3,150);
            button(a,240,342,250,64,o->sky_valid?"VER AHORA":"VER DEMO",true);
            break;
        case OS_NOTES: note_draw(a,o); break;
        case OS_TASKS: tasks_draw(a,o); break;
        case OS_INBOX: inbox_draw(a,o,now); break;
        case OS_MUSIC: music_draw(a,o); break;
        case OS_LOCATE:
            label(a,178,o->linked?"MOVIL CONECTADO":"CONECTA ANDROID",3,o->linked?WHITE:AMBER);
            button(a,240,300,244,72,"HACER SONAR",o->linked);
            break;
        case OS_POWER: power_draw(a,o); break;
        case OS_DIAG: diag_draw(a,o); break;
        case OS_RING: ring_draw(a,o->ring); break;
        default: break;
    }
}
