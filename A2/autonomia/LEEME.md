# Còdol · Prueba de 72 horas con «Hola, Còdol»

**Estado abierto.** Se ha comprobado el cálculo y se ha probado el detector de la A2 con señales sintéticas. Faltan el prototipo cualificado, el pack definitivo y los registros de banco con voz real. Ninguna cifra de autonomía de esta carpeta procede de una descarga física.

## Qué decide la prueba

Con 2.500 mAh nominales y el 85 % aprovechable supuesto en A2 hay **2.125 mAh para 72 h**, equivalentes a **29,514 mA de media en batería**. La descarga nominal sin reserva permitiría 34,722 mA. El 15 % es un margen de diseño propuesto. Hay que caracterizar la capacidad útil real hasta el corte del sistema con el pack, la temperatura, la edad y la carga previstos. Si el fabricante garantiza menos capacidad que la nominal, usar el menor valor. Al cambiar de pack hay que recalcular el margen.

El T5848 detecta actividad acústica. El ESP32-S3 de la A2 también segmenta el audio y compara hasta tres ejemplos mediante [activación local](../../firmware/ACTIVACION.md). Hay que medir la pronunciación real de «Còdol», el rechazo de ruido y el gasto de cada intento.

### Elección de arquitectura

| Opción | Consumo típico del micrófono a 1,8 V | Riesgo que se debe medir |
|---|---:|---|
| AAD D2 con SCK parado | 110 µA | No proporciona audio I²S mientras espera. El arranque del procesador y de la captura puede recortar «Hola». |
| AAD D1 con SCK a 768 kHz | 137 µA | Permite guardar audio previo, pero requiere reloj, captura, DMA y memoria activos. |
| AAD analógico | 20 µA | Umbral absoluto mínimo de 60 dB SPL, sin audio previo. Puede omitir voces lejanas. |

**Propuesta de prueba.** El código actual usa D1 y hasta 120 ms de audio previo, seis bloques de 320 muestras. Evaluar si conviene ampliarlo a 500 ms. Usarlo como referencia para medir D2 con reanudación rápida. Comparar ambos reproduciendo las mismas grabaciones. Medir a la vez el comienzo acústico, MIC_IRQ, SCK y la primera muestra válida. Si D2 pierde sílabas o frases, descartar su ahorro en ese perfil. El consumo en sueño profundo del chip no describe D1. A 80 MHz, Espressif da 22,0–36,1 mA típicos en WAITI y 28,4–42,6 mA en una prueba de un núcleo con accesos de 32 bits según los relojes de periféricos. La PSRAM puede sumar consumo. Son cifras del fabricante para condiciones concretas en 3,3 V, no mediciones de Còdol en batería.

## Presupuesto reproducible

Los valores siguientes son **supuestos deliberados para localizar el umbral**, expresados en corriente total de batería. Incluyen por hipótesis todas las pérdidas, los periféricos y el convertidor. No se debe aplicar otra eficiencia ni sumar las corrientes de los rieles. Para sustituirlos, medir cada estado completo y el tiempo ocupado, incluyendo arranques, ruido y reintentos de red.

| Escenario simulado | Espera | Verificación a 60 mA | Interacción a 220 mA | Media | Horas teóricas |
|---|---:|---:|---:|---:|---:|
| D1 con búfer y espera ajustada | 24 mA | 60 s/h | 60 s/h | 27,87 mA | 76,26 h |
| D1 con mayor carga | 36 mA | 60 s/h | 60 s/h | 39,47 mA | 53,84 h |
| D2 en ambiente ruidoso | 1 mA | 1.800 s/h | 60 s/h | 34,15 mA | 62,23 h |

Para el primer perfil, el consumo en espera debe quedar en **25,704 mA o menos**, antes de descontar la incertidumbre. Para D2 con espera de 1 mA y el mismo uso sólo caben **1.517 s/h** de verificación a 60 mA. Si el ruido obliga a procesar voz más de unos 25 min/h, se agota el margen. La proyección lineal no cubre variaciones de tensión, pérdidas por picos ni el corte por baja tensión.

Desde esta carpeta con Python 3.9 o posterior, sin dependencias externas, ejecutar estos comandos. El segundo usa 24, 60 y 220 mA, 60 s/h verificando y 60 s/h de interacción. El tercero muestra el efecto de reducir la batería a 2.000 mAh.

```sh
python3 -B presupuesto.py
python3 -B presupuesto.py --caso 24 60 220 60 --uso 60
python3 -B presupuesto.py --capacidad 2000
python3 -B -m unittest -v
```

El CSV de `simulacion/` sólo sirve para comparar hipótesis. Las pruebas generan datos en memoria o directorios temporales y comprueban integración ponderada de 72 h sintéticas, errores de medida, interrupciones, duplicados y emparejamiento de eventos.

## Comprobaciones de señal antes de medir

1. **MK1 y U5.** Revisar el pull-down de SD18. A2 conserva R24 de 100 kΩ, recomendado por TDK en la salida triestado. El TXU0304 aporta unos 5 MΩ típicos. Verificar el desacoplo local de 100 nF junto al pin 7 y la integridad del puerto acústico en la carcasa.
2. **THSEL.** El archivo `t5848_thsel.h` genera las 17 escrituras lógicas de ejemplo para D1 o D2 de la hoja de datos. No controla GPIO. Tras estabilizar V18, suministrar SCK de 100 kHz durante la configuración y comprobar que THSEL parte bajo, pese a R19. Cada pulso expresa ciclos altos y bajos del reloj. Comprobar el acuse de unos 12 µs en WAKE al habilitar, sin contarlo como voz. Para D2 mantener SCK entre 50 y 200 kHz al menos 2 ms antes de pararlo. SCK y WS quedan bajos en reposo. Reprogramar tras perder alimentación. Ajustar los umbrales con datos separados del ensayo.
3. **Captura.** En D1 verificar en el propio micrófono WS de 16 kHz, SCK de 768 kHz y 48 ciclos por trama estéreo. Usar I²S Philips con dos ranuras de 24 bits, reloj maestro múltiplo de 384 si procede y 16 bits útiles del canal izquierdo, seleccionado por LR a masa. Comprobar alineación y signo en DMA. Las configuraciones de 32 y 64 ciclos por trama a 16 kHz darían 512 kHz y 1,024 MHz, ambas fuera de la banda de bajo consumo de 600–800 kHz.
4. **Bus compartido.** El MAX98357A de la A2 comparte WS y BCLK con el T5848. Mantener AMP_EN bajo en escucha. R25 de 22 kΩ y R12 de 100 kΩ controlan SD_MODE para reproducir el canal izquierdo. Comprobar el margen con SYS bajo, el estado del expansor durante el encendido y el apagado del amplificador antes de volver a escuchar. Véase [Potencia y audio](../potencia/POTENCIA.md).

La prueba opcional en C99 decodifica las 34 tramas de D1 y D2 y verifica los valores y duraciones lógicas. Queda por medir la temporización real y confirmar el acuse.

```sh
cc -std=c99 -Wall -Wextra -Werror -pedantic test_thsel.c -o test_thsel
./test_thsel
```

## Ensayo propuesto de aceptación

**No conectar una celda real a la A2 en el estado actual.** Este ensayo empieza sólo después de validar la alimentación, la protección, la disipación y el pack con su documentación. Las comprobaciones previas con simulador de batería excluyen la capacidad química. El ensayo final exige el pack real y debe respetar los límites del fabricante.

1. Identificar unidad, revisión, firmware y modelo, pack, instrumento y calibración. Documentar temperatura, ruido, brillo, distancia, volumen, conexión y estado inicial de carga. Usar las mismas condiciones en todas las repeticiones. Conservar los originales y sincronizar las marcas temporales con un único reloj de ensayo.
2. Medir en serie con el pack a la entrada de batería, con USB ausente y sin alimentación indirecta desde programador, UART o sondas. Usar un instrumento que integre de forma continua desde reposo hasta los picos de radio, verificar su caída de tensión, saturación y carga integrada contra pulsos conocidos. Registrar medias integradas de hasta 1 s. Una lectura instantánea por segundo puede perder casi todos los picos. Definir la incertidumbre combinada de ganancia y offset según el montaje.
3. Ejecutar 72 h seguidas con pantalla, WiFi y amplificador apagados mientras espera. Repartir en cada día 8 h de silencio doméstico, 8 h con conversaciones y 8 h con TV o música sin la frase objetivo. Registrar niveles acústicos y añadir distractores parecidos. Reproducir una frase independiente por cada bloque de 20 min, en instante variable entre el minuto 1 y el 19, alternando voces, velocidades, orientaciones y distancias de 1 y 3 m. Reservar grabaciones ajenas al entrenamiento. Tras cada reconocimiento ejecutar 20 s de interacción representativa con radio, pantalla y audio. Incluir también cualquier interacción espuria. Verificar la duración de uso en los registros de firmware.
4. Registrar el final real de cada emisión desde el reproductor y todas las decisiones positivas del clasificador desde el dispositivo. Para evaluar el reconocimiento, una decisión entre 300 ms antes y 1.500 ms después del final cubre una única emisión. Las demás, incluidos duplicados, cuentan como falsas. La salida WAKE del micrófono es sólo diagnóstico. Vigilar la salud de la escucha durante toda la prueba, incluidas las transiciones de estado.
5. Criterios de ingeniería propuestos, sujetos al perfil de uso. Debe haber 72 h completas, sin alimentación externa, reinicios, pérdida de datos, fallos de escucha ni caídas por debajo del mínimo documentado. La carga con error debe respetar la reserva del 15 %. Se proponen al menos 206 aciertos sobre 216 (≥95 %), al menos uno por hora y como máximo tres falsas activaciones en total. Confirmar la operatividad al final y revisar por separado el rendimiento por ambiente. Repetir en tres unidades y con packs representativos antes de generalizar. El análisis automático no comprueba el origen de las grabaciones, la acústica, el perfil de uso ni la calibración.

## Formato y ejecución

Copiar `plantillas/` a una carpeta de ensayo y rellenar los tres archivos en UTF-8. Declarar `BANCO` en `origen` sólo para mediciones reales. En el JSON usar fecha UTC `AAAA-MM-DDThh:mm:ssZ`, capacidad nominal de hasta 2.500 mAh, mínimo de tensión documentado para el sistema y pack, y errores de medida positivos o cero, con al menos uno mayor que cero. El límite superior calculado es carga integrada × (1 + error porcentual / 100) + 72 h × error absoluto en mA.

- `consumo.csv` usa milisegundos enteros con intervalos contiguos [inicio, fin) desde 0 hasta 259200000, de 1 a 1.000 ms cada uno. La corriente de descarga media es positiva y la tensión es la mínima del intervalo. Marcar 1 si en cualquier instante hubo USB o aporte externo, reinicio, fallo de escucha o pérdida/saturación de datos, y 0 en otro caso. Usar coma de separación y punto decimal. No interpolar huecos.
- `eventos.csv` intercala filas `fin_frase` y `kws` en orden temporal creciente o igual, con la misma referencia de tiempo. No suprimir falsos positivos. No usar la detección del producto para generar la referencia de voz.

```sh
python3 -B analizar.py ruta_del_ensayo
```

El código de salida 2 indica entrada incompleta o inválida, 1 señala criterios incumplidos y 0 indica que el registro satisface las comprobaciones automáticas. Ningún código certifica por sí solo las 72 h. Revisar la evidencia física, el cumplimiento del perfil y los archivos originales.

## Fuentes de contraste

- [TDK T5848, DS-000479 rev. 1.0](https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/8902/MMMICT5848-00-012.pdf), tablas 3, 4 y 10, secciones 5.2–5.7 y 6.3.
- [Texas Instruments TXU0304](https://www.ti.com/lit/ds/symlink/txu0304.pdf), sección 9.3.1.1.
- [Espressif ESP32-S3-WROOM-1 y 1U](https://documentation.espressif.com/esp32-s3-wroom-1_wroom-1u_datasheet_en.pdf), tablas 6-3 y 6-6. [ESP32-S3](https://documentation.espressif.com/esp32_s3_datasheet_en.pdf), tablas 5-9 y 5-10.
- [Espressif, I²S del ESP32-S3](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/peripherals/i2s.html), [WakeNet](https://docs.espressif.com/projects/esp-sr/en/latest/esp32s3/wake_word_engine/README.html) y [personalización](https://docs.espressif.com/projects/esp-sr/en/latest/wake_word_engine/ESP_Wake_Words_Customization.html).
- [Analog Devices MAX98357A](https://www.analog.com/media/en/technical-documentation/data-sheets/max98357a-max98357b.pdf), selección de canal, niveles y formato I²S.
