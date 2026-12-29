/* Pass the reserved .s16 files from pruebas/frases_base.py --examen.
 * Simulate a continuous capture in 320-sample chunks with padding. */
#include "vad.h"
#include "kws.h"
#include "wake175.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>

static int16_t phrase[CODOL_KWS_MAX_SAMPLES], samples[64000];
static int matrix[3][3];

int main(int argc, char **argv) {
    vad_t v;
    vad_reset(&v);
    int baseline=0, splits=0;
    for(int i=1;i<argc;i++) {
        memset(samples,0,sizeof samples);
        FILE *f=fopen(argv[i],"rb");
        if(!f) { perror(argv[i]); return 1; }
        const char *path=strrchr(argv[i],'/');
        int target=(path?path+1:argv[i])[0]-'0';
        if(target<0 || target>2) return 1;
        size_t len=fread(samples+16000,2,32000,f);
        if(len<4800 || getc(f)!=EOF || ferror(f)) return 1;
        fclose(f);
        int raw=wake175_predict(samples+16000,len,NULL);
        baseline+=(target==raw);
        int got=WAKE_OTHER,segments=0;
        for(int p=0;p<64000;p+=FRAME) {
            size_t n=vad_feed_wake(&v,samples+p,phrase,CODOL_KWS_MAX_SAMPLES);
            if(!n) continue;
            segments++;
            int hit=wake175_predict(phrase,n,NULL);
            if(hit!=WAKE_OTHER) got=hit;
        }
        if(segments!=1) splits++;
        matrix[target][got]++;
    }
    printf("Aciertos con cortes originales %d, cortes múltiples o ausentes %d de %d\n",baseline,splits,argc-1);
    for(int i=0;i<3;i++) printf("%d %d %d\n",matrix[i][0],matrix[i][1],matrix[i][2]);
    return argc==481?0:1;
}
