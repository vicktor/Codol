/* Real firmware pixels. No appliance, network, audio or credentials. */
#include <stdio.h>
#include "card175.h"
#include "coat03.h"
#include "companion175.h"
#include "scale175.h"

enum { GAP=18, WIDTH=3*SIDE175+4*GAP, HEIGHT=SIDE175+2*GAP };
static uint16_t src[480*480], map[SIDE175];
static unsigned char rgb[HEIGHT][WIDTH][3];
static void capture(int slot) {
    for(int y=0;y<SIDE175;y++) for(int x=0;x<SIDE175;x++) {
        int a=2*x+1-SIDE175, b=2*y+1-SIDE175;
        if(a*a+b*b>SIDE175*SIDE175) continue;
        unsigned c=src[480*map[y]+map[x]];
        unsigned char *p=rgb[y+GAP][GAP+slot*(GAP+SIDE175)+x];
        p[0]=(c>>11)*255/31;
        p[1]=((c>>5)&63)*255/63;
        p[2]=(c&31)*255/31;
    }
}
int main(void) {
    scale175_map(map);
    for(int i=0;i<HEIGHT;i++) for(int j=0;j<WIDTH;j++) {
        rgb[i][j][0]=19; rgb[i][j][1]=27; rgb[i][j][2]=39;
    }
    face_draw(src,LISTENING,960,73,3);
    letters(src,"ESCUCHO  IA",407,3,18,0xcefc);
    coat03_draw(src,1,0xB8FBE0,0x41BFC6);
    capture(0);
    const char action[109]="ENCENDER SALON";
    companion175_action(src,action,"ILUMINACION",true);
    capture(1);
    card175_draw(src,(card175_t){.kind=CARD_WASH},540);
    coat03_draw(src,1,0xB8FBE0,0x41BFC6);
    capture(2);
    return fwrite(rgb,1,sizeof rgb,stdout)==sizeof rgb?0:1;
}
