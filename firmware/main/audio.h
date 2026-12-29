#pragma once

#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Inicializar después del expansor de E/S. Llamar desde una sola tarea. */
esp_err_t codol_audio_init(void);

/** PCM mono con signo, 16 bits a 16 kHz. Sólo usar el bloque con ESP_OK.
 * ESP_ERR_INVALID_RESPONSE indica discontinuidad de la captura por desborde.
 */
esp_err_t codol_audio_read(int16_t *pcm, size_t frames);

/** Reproduce una respuesta PCM mono de 16 kHz en RAM, con atenuación de 12 dB.
 * Bloquea hasta silenciar U7 y descarta la captura de la reproducción.
 */
esp_err_t codol_audio_play(const int16_t *pcm, size_t frames);

/** Tono de comprobación. Descarta la captura durante la reproducción. */
esp_err_t codol_audio_beep(void);

/** Nivel del último bloque DMA de salida, de 0 a 100. Lectura desde la tarea
 * gráfica permitida. Vale cero en silencio o sin el panel experimental.
 */
unsigned codol_audio_output_level(void);

/** Visema estimado a partir de la salida de audio. Solo en la tarea de pantalla. */
unsigned codol_audio_mouth(void);

#ifdef __cplusplus
}
#endif
