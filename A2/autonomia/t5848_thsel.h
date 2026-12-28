#ifndef CODOL_T5848_THSEL_H
#define CODOL_T5848_THSEL_H

#include <stdint.h>

/* TDK DS-000479 rev. 1.0, §§5.3 y 5.6.11–12. Vector lógico, sin GPIO.
   Reproducir con reloj estable de 100 kHz. Duraciones en ciclos de SCK.
   THSEL debe estar bajo ANTES del piloto. Cada pulso alto acaba en bajo. */
typedef struct {
    uint16_t alto;
    uint16_t bajo;
} codol_pulso;

enum { CODOL_N_REG = 17, CODOL_N_PULSOS = 26 };

static inline int codol_thsel(unsigned modo, unsigned indice, codol_pulso *salida) {
    static const uint8_t reg[CODOL_N_REG-1][2] = {
        {0x5C,0},{0x3E,0},{0x6F,0},{0x3B,0},{0x4C,0},
        {0x29,0},{0x2A,0},{0x2B,0x16},{0x2C,0x32},{0x2D,0xC0},
        {0x2E,0},{0x2F,0},{0x30,0},{0x31,0x13},{0x32,0x41},{0x33,0x24}
    };
    if ((modo != 1 && modo != 2) || indice >= CODOL_N_REG || !salida) return -1;
    const uint32_t dir = indice < CODOL_N_REG-1 ? reg[indice][0] : 0x29;
    const uint32_t dato = indice < CODOL_N_REG-1 ? reg[indice][1] : modo;
    const uint32_t trama = (0xA6u << 16) | (dir << 8) | dato;
    salida[0] = (codol_pulso){10,10};
    for (unsigned j = 0; j < 24; ++j) {
        salida[j+1] = (codol_pulso){(trama >> (23-j)) & 1u ? 30 : 10, 10};
    }
    salida[25] = (codol_pulso){150,10};
    return 0;
}
#endif
