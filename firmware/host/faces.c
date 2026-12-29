#include <stdio.h>
#include "face.h"
static uint16_t buf[480*480];
int main(void) {
    static const unsigned ms[MOODS]={900,360,1330,880,850,210,600};
    for(int s=REST;s<MOODS;s++){
        face_draw(buf,(enum codol_mood)s,ms[s],80,2);
        if(fwrite(buf,sizeof buf,1,stdout)!=1) return 1;
    }
    return 0;
}
