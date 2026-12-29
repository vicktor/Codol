#pragma once
#include <stdint.h>
enum codol_mood { REST, READY, LISTENING, THINKING, SPEAKING, LEARNING, FAILURE, MOODS };
enum face_damage { FACE_FULL=0, FACE_HALO, FACE_MOUTH, FACE_BODY };
enum pelusa_gesture {
    PELUSA_SALUDAR, PELUSA_PREGUNTAR, PELUSA_CONTESTAR, PELUSA_DORMIR,
    PELUSA_PREOCUPARSE, PELUSA_ENFADARSE, PELUSA_HABLAR,
    PELUSA_ESCUCHAR, PELUSA_PENSAR, PELUSA_ACTIVAR, PELUSA_DUDA, PELUSA_EXITO,
    PELUSA_ABRAZO, PELUSA_CUMPLEANOS, PELUSA_FELICITAR, PELUSA_REGALO,
    PELUSA_CALENDARIO, PELUSA_CORREO, PELUSA_BUSCAR, PELUSA_PARPADEAR, PELUSA_RESPIRAR,
    PELUSA_GESTURES
};
enum {
    CODOL_FACE_CONTENT_RADIUS=172,
    PELUSA_X=150, PELUSA_Y=150, PELUSA_SIZE=180,
    PELUSA_MOUTH_X=224, PELUSA_MOUTH_Y=238,
    PELUSA_MOUTH_W=32, PELUSA_MOUTH_H=28, PELUSA_MOUTHS=9
};

/* RGB565 de 480 × 480. Tiempo desde la entrada en el estado. Nivel 0..100. */
void face_draw(uint16_t *pixels, enum codol_mood mood, uint32_t ms, unsigned energy, int takes);
/* Conserva el disco central y las esquinas fuera del panel. */
void face_draw_halo(uint16_t *pixels, enum codol_mood mood, uint32_t ms, unsigned energy);
/* Dos cuadros seguidos del mismo estado LISTENING o SPEAKING en el mismo búfer. */
enum face_damage face_update_voice(uint16_t *pixels, enum codol_mood mood,
                                   uint32_t ms, unsigned energy, uint32_t prev_ms, unsigned prev_energy);
/* Previsualización de las secuencias originales, incluido el habla de ejemplo. */
void face_draw_gesture(uint16_t *pixels, enum pelusa_gesture gesture, uint32_t ms);
/* Solo sobre la postura frontal centrada de SPEAKING. 0 es la sonrisa cerrada. */
void face_draw_mouth(uint16_t *pixels, unsigned viseme);
