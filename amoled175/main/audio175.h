#pragma once

#include "audio.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Nivel de la salida física para el halo de Pelusa, de 0 a 100. */
unsigned audio175_volume(void);
void audio175_set_volume(unsigned percent);

/** Antes de dormir, con el bus I2C aún encendido y sin captura en curso.
 * Silencia el amplificador, pone los códecs en reposo y libera I2S.
 * power175 mantiene PA bajo mientras la CPU duerme.
 */
esp_err_t audio175_sleep(void);

#ifdef __cplusplus
}
#endif
