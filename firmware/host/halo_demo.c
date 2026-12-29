/* Vista silenciosa de la demo del Mac con los mismos niveles sintéticos. */
#include <math.h>
#include <stdio.h>
#include "face.h"

static uint16_t pixels[480*480];

static float volume(unsigned ms) {
    double t=(ms%1500)*.001;
    if(t>=1.16) return 0;
    double syllable=.5-.5*cos(6.28318530718*(3.4*t+.55*t*t));
    return (float)(100*(.72+.23*sin(11*t))*syllable);
}

int main(void) {
    static const struct { unsigned start; enum codol_mood mood; } stages[]={
        {0,READY},{1500,LISTENING},{4500,THINKING},{6000,SPEAKING},{10500,REST}
    };
    float level=0;
    unsigned stage=0;
    for(unsigned frame=0;frame<12*30;frame++) {
        unsigned now=frame*1000/30;
        if(stage+1<sizeof stages/sizeof stages[0] && now>=stages[stage+1].start) {
            stage++;
            level=0;
        }
        unsigned ms=now-stages[stage].start;
        enum codol_mood mood=stages[stage].mood;
        float target=(mood==LISTENING || mood==SPEAKING)?volume(ms):0;
        level+=(target-level)*(target>level?.65f:.25f);
        face_draw(pixels,mood,ms,(unsigned)level,0);
        if(fwrite(pixels,sizeof pixels,1,stdout)!=1) return 1;
    }
    return 0;
}
