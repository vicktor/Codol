#pragma once

#include <stdbool.h>
#include "audio.h"
void audio175_echo(unsigned noise,bool enable);
bool audio175_interrupted(void);
esp_err_t audio175_chunk(const int16_t *pcm,size_t n,bool first,bool last);
esp_err_t audio175_test_tones(void);
void audio175_levels(unsigned *a,unsigned *b);

#ifdef __cplusplus
extern "C" {
#endif

/** Nivel de la salida física para el halo de Pelusa, de 0 a 100. */
unsigned audio175_volume(void);
void audio175_set_volume(unsigned percent);

/** Desde reposo abre solo la salida. No sondea el ES7210 ni crea RX.
 * Antes de volver a capturar llama a audio175_sleep y codol_audio_init. */
esp_err_t audio175_speaker_only(void);

/** Misma tarea que play y beep. La función debe ser rápida, sin bloqueo.
 * Si devuelve true, se silencia el PA y se indica ESP_ERR_INVALID_STATE.
 * Se conserva entre aperturas. Pasar NULL para quitarla. */
void audio175_interrupt_when(bool (*fn)(void));

/** Antes de dormir, con el bus I2C aún encendido y sin captura en curso.
 * Silencia el amplificador, pone los códecs en reposo y libera I2S.
 * power175 mantiene PA bajo mientras la CPU duerme.
 */
esp_err_t audio175_sleep(void);

#ifdef __cplusplus
}
#endif
