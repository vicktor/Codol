/* Decodificación local de vectores. No verifica el bus físico. Compilar como C99. */
#include "t5848_thsel.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    const unsigned referencia[] = {
        0x5C00,0x3E00,0x6F00,0x3B00,0x4C00,0x2900,0x2A00,0x2B16,
        0x2C32,0x2DC0,0x2E00,0x2F00,0x3000,0x3113,0x3241,0x3324
    };
    codol_pulso pulsos[CODOL_N_PULSOS];
    assert(codol_thsel(3,0,pulsos) == -1);
    assert(codol_thsel(1,17,pulsos) == -1);
    assert(codol_thsel(2,1,NULL) == -1);
    for (unsigned m = 1; m <= 2; ++m) {
        for (unsigned i = 0; i < CODOL_N_REG; ++i) {
            assert(codol_thsel(m,i,pulsos) == 0);
            assert(pulsos[0].alto == 10 && pulsos[0].bajo == 10);
            assert(pulsos[25].alto > 128);
            unsigned palabra = 0;
            for (unsigned k = 1; k <= 24; ++k) {
                assert(pulsos[k].alto == 10 || pulsos[k].alto == 30);
                assert(pulsos[k].bajo == 10);
                palabra = (palabra << 1) | (pulsos[k].alto == 30);
            }
            assert((palabra >> 16) == 0xA6);
            assert((palabra & 0xFFFF) == (i == 16 ? 0x2900 + m : referencia[i]));
        }
    }
    puts("D1 y D2: 34 tramas lógicas verificadas. Sin mediciones físicas.");
    return 0;
}
