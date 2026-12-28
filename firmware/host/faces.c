#include <stdio.h>
#include "face.h"
static uint16_t buf[480*480];
int main(void) {
    for(int s=REST;s<MOODS;s++){
        face_draw(buf,(enum codol_mood)s,1210,80,2);
        if(fwrite(buf,sizeof buf,1,stdout)!=1) return 1;
    }
    return 0;
}
