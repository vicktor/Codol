/* Silent preview of the Mac demo. Simulated energy, no recordings. */
#include <math.h>
#include <stdio.h>
#include "face.h"

static uint16_t pixels[480*480];

int main(void) {
    float level=0;
    for (unsigned frame=0;frame<9*30;frame++) {
        unsigned ms=frame*1000/30;
        enum codol_mood mood=ms<3500 ? LISTENING : ms<5300 ? THINKING : SPEAKING;
        float t=ms*.001f;
        float target=44.f+24.f*sinf(7*t)+18.f*sinf(13*t);
        level+=(target-level)*(target>level?.65f:.25f);
        face_draw(pixels,mood,ms,(unsigned)level,0);
        if (fwrite(pixels,sizeof pixels,1,stdout)!=1) return 1;
    }
    return 0;
}
