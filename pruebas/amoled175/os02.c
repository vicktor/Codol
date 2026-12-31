/* Capture the 16 sample states of Còdol OS from the firmware renderer.
 * All names, measurements, alerts and events are synthetic. */
#include "os175.h"
#include "scale175.h"
#include <stdio.h>

static uint16_t src[480*480],capture[SIDE175*SIDE175],map[SIDE175];
static unsigned char image[SIDE175*4][SIDE175*4][3];

static void render(const os175_t *o,int idx) {
    os175_draw(src,o,1000);
    for(unsigned k=0;k<scale175_count(FACE_FULL);k++) {
        rect175_t r=scale175_rect(FACE_FULL,k);
        scale175_pack(capture+SIDE175*r.y,src,map,r);
    }
    for(int y=0;y<SIDE175;y++) for(int x=0;x<SIDE175;x++) {
        int a=2*x+1-SIDE175,b=2*y+1-SIDE175;
        uint16_t c=(a*a+b*b>SIDE175*SIDE175)?0x1085:__builtin_bswap16(capture[y*SIDE175+x]);
        unsigned char *p=image[(idx/4)*SIDE175+y][(idx%4)*SIDE175+x];
        p[0]=(c>>11)*255/31;
        p[1]=((c>>5)&63)*255/63;
        p[2]=(c&31)*255/31;
    }
}
int main(void) {
    os175_t o;
    scale175_map(map);
    os175_load(&o,(os175_saved_t){.alarm_minute=7*60+45,.local_q=4,.second_q=-20,.alarm_on=1},(os175_timers_t){0});
    o.epoch=1798708560;
    o.usb=o.linked=o.online=o.charging=o.sky_valid=true;
    o.battery=80;o.brightness=65;o.volume=45;
    o.sky=(weather175_t){.code=63,.humidity=89,.hour=10,.minute=15,.day=true,.temp=12,.feels=10,.rain10=13,.wind=11,.city="DEMO"};
    os175_line(&o,2,"COMPRAR CAFE",18);
    os175_line(&o,6,"LLAMAR A ANA",18);
    os175_line(&o,10,"REVISAR PROPUESTA",18);
    os175_line(&o,3,"10:30 REUNION",18);
    o.diag.energy=67;o.diag.mic_a=39;o.diag.mic_b=35;o.diag.noise=8;
    os175_notice(&o,"CORREO        ANA                   NOS VEMOS EN DIEZ MINUTOS EN LA     PLAZA.",0);
    o.can_reply=true;
    o.page=OS_MENU;render(&o,0);
    o.page=OS_CONTROL;render(&o,1);
    o.page=OS_DESK;o.saved.desk=1;render(&o,2);
    o.page=OS_CLOCK;o.saved.face=1;render(&o,3);
    o.page=OS_CALENDAR;render(&o,4);
    o.page=OS_TIMER;render(&o,5);
    o.page=OS_ALARM;render(&o,6);
    o.page=OS_POMODORO;o.timers.deadline[2]=o.epoch+1147;render(&o,7);
    o.page=OS_HOME;o.saved.desk=2;render(&o,8);
    o.page=OS_INBOX;render(&o,9);
    o.page=OS_TASKS;o.task_done=1;render(&o,10);
    o.page=OS_MUSIC;render(&o,11);
    o.page=OS_CALC;o.number=32500;render(&o,12);
    o.page=OS_DIAG;o.slide=3;render(&o,13);
    o.page=OS_POWER;render(&o,14);
    o.page=OS_CLOCK;o.saved.face=2;render(&o,15);
    return fwrite(image,1,sizeof image,stdout)==sizeof image?0:1;
}
