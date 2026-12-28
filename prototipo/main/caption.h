#pragma once
#include <stdbool.h>
#include "face.h"

/* Five columns, bit 0 is the top row. Use a short label inside the circle. */
static inline void caption(uint16_t *pixels,enum codol_mood mood,bool online) {
    static const uint8_t font[26][5]={
      {126,9,9,9,126},{127,73,73,73,54},{62,65,65,65,34},{127,65,65,34,28},
      {127,73,73,73,65},{127,9,9,9,1},{62,65,73,73,122},{127,8,8,8,127},
      {65,65,127,65,65},{32,64,65,63,1},{127,8,20,34,65},{127,64,64,64,64},
      {127,2,12,2,127},{127,4,8,16,127},{62,65,65,65,62},{127,9,9,9,6},
      {62,65,81,33,94},{127,9,25,41,70},{38,73,73,73,50},{1,1,127,1,1},
      {63,64,64,64,63},{31,32,64,32,31},{63,64,56,64,63},{99,20,8,20,99},
      {3,4,120,4,3},{97,81,73,69,67}
    };
    const char *labels[MOODS]={"TOCA",online?"TOCA  IA":"TOCA  ECO",
        online?"VOZ A IA":"ECO LOCAL","CONSULTA IA",online?"VOZ IA":"ECO LOCAL","REPITE","ERROR"};
    const char *s=labels[mood];
    int length=0;
    while(s[length]) ++length;
    for(int i=0;i<length;++i) {
        if(s[i]==' ') continue;
        for(int x=0;x<5;++x) for(int y=0;y<7;++y) {
            if(!(font[s[i]-'A'][x]&(1<<y))) continue;
            for(int j=0;j<3;++j) for(int k=0;k<3;++k)
                pixels[(407+y*3+j)*480+241-length*9+i*18+x*3+k]=0xcefc;
        }
    }
}
