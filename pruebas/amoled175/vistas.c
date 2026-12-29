#include <stdio.h>
#include "face.h"
#include "letters.h"
#include "gallery175.h"
#include "scale175.h"
static uint16_t src[480*480], map[466];
int main(void){
    scale175_map(map);
    const char *labels[MOODS]={"","HOLA CODOL","ESCUCHO  IA","CONSULTA IA","VOZ IA","TU FRASE","OTRA VEZ"};
    for(int s=1;s<=8;s++){
        if(s<7){
            face_draw(src,s,970,50,2);
            if(s==4)face_draw_mouth(src,7);
            letters(src,labels[s],407,3,18,0xcefc);
        } else if(s==7)face_draw_gesture(src,PELUSA_RESPIRAR,14200);
        else gallery175_draw(src,15,300);
        for(int y=0;y<466;y++)for(int x=0;x<466;x++){
            int u=x-233,v=y-233;
            uint16_t c=(u*u+v*v>233*233)?0x1082:src[map[y]*480+map[x]];
            putchar((c>>11)*255/31);putchar(((c>>5)&63)*255/63);putchar((c&31)*255/31);
        }
    }
}
