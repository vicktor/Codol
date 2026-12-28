#pragma once
#include <stdbool.h>
#include "face.h"

#include "letters.h"
static inline void caption(uint16_t *pixels,enum codol_mood mood,bool online) {
    const char *labels[MOODS]={"TOCA",online?"TOCA  IA":"TOCA  ECO",
        online?"VOZ A IA":"ECO LOCAL","CONSULTA IA",online?"VOZ IA":"ECO LOCAL","REPITE","ERROR"};
    letters(pixels, labels[mood], 407, 3, 18, 0xcefc);
}
