#pragma once
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* PCM16 mono a 16 kHz, preferiblemente 640–1024 muestras (40–64 ms).
 * Un gesto acústico aproximado por ventana, sin memoria entre llamadas.
 * 0 cierre, 1–2 apertura genérica, 3–7 A E I O U, 8 fricción labial. */
unsigned codol_viseme(const int16_t *pcm, size_t count);

#ifdef __cplusplus
}
#endif
