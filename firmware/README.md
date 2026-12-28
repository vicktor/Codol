# Firmware Còdol A2

Aplicación de banco para ESP32-S3-WROOM-1U-N8R8. La consola usa USB Serial/JTAG porque GPIO43 y GPIO44 forman parte del bus RGB. La configuración de partida usa flash de 8 MB, PSRAM octal, captura I²S a 16 kHz, detector acústico D1 y detección local de frase. La pantalla experimental y el envío de audio por red quedan desactivados de fábrica.

![Siete expresiones dibujadas por el firmware](graficos/expresiones.png)

## Compilar

Con [ESP-IDF v5.4.2 para ESP32-S3](https://docs.espressif.com/projects/esp-idf/en/v5.4.2/esp32s3/get-started/index.html) instalado, ejecutar desde esta carpeta en una terminal con el entorno de Espressif activo. En una copia nueva se usan los valores de [sdkconfig.defaults](sdkconfig.defaults).

```sh
idf.py set-target esp32s3
idf.py menuconfig
idf.py build
```

Antes de conectar una placa, leer [el protocolo de alimentación](../A2/potencia/BANCO.md). Mantener JP1 y JP2 abiertos. Trabajar con simulador de batería y límites de banco verificados. El límite USB inicial puede ser insuficiente para el arranque. No usar la batería real. Comprobar tensiones y arranque con el pulsador libre. Conectar la antena a U1 antes de activar Wi-Fi. Tras validar el hardware, usar el puerto serie real.

```sh
idf.py -p /dev/cu.usbmodemXXXX flash monitor
```

Si la aplicación no arranca, comprobar EN, BOOT y el estado de GPIO46. El proyecto trata los errores graves de inicialización como fallos de banco. Detener la alimentación si hay reinicios o consumo anómalo. En el menú Còdol A2, activar la pantalla únicamente tras verificar el flex, la tensión VLCD, los niveles, el encendido y el apagado. El [controlador y las secuencias de inicialización](PANEL.md) requieren ensayos en el panel concreto.

## Interacción

| Acción | Respuesta prevista |
|---|---|
| Pulsar y soltar SW1 entre 50 ms y 1,8 s | Escuchar tras el tono o cancelar una captura en curso |
| Mantener desde 1,8 s hasta menos de 6,5 s | Aprender la frase con tres ejemplos, uno por señal sonora |
| Mantener al menos 6,5 s y soltar | Borrar el perfil local de activación |
| Decir la frase entrenada | Activar la escucha y esperar al tono antes de preguntar |
| Tocar la pantalla encendida | Escuchar desde el saludo o cancelar la captura |

El [bucle de control](main/main.c) toma bloques de 20 ms. El [detector de actividad](main/vad.c) conserva hasta 120 ms de audio inicial. La [activación local](ACTIVACION.md) compara características de voz por distancia temporal dinámica. El perfil se guarda en NVS. Las plantillas son datos sensibles y la configuración de desarrollo no incluye cifrado de almacenamiento. Este mecanismo no identifica de forma segura al hablante.

El equipo mantiene activo el micrófono en espera. El modo de reposo apaga el panel. No se ha medido el gasto en batería. Sin red, el flujo de pregunta devuelve un tono local. Con red, la aplicación envía la pregunta tras la activación, con máximo de 8 s, y reproduce hasta 20 s de respuesta. El procesamiento de red y la reproducción son bloqueantes. No hay interrupción por voz durante ese intervalo.

## Voz por HTTPS, opcional

Configurar [el servidor](../relay/README.md) por separado. Tras probar el panel, habilitar CODOL_VOICE en menuconfig. Introducir SSID, clave Wi-Fi, URL HTTPS completa terminada en /voice y un token exclusivo del dispositivo de al menos 32 caracteres. Configurar el mismo secreto en CODOL_TOKEN en el servidor. La clave del proveedor pertenece exclusivamente al servidor. Se requiere hora sincronizada por SNTP y un certificado público de confianza. Mantener privados sdkconfig, binarios personalizados, volcados y grabaciones. Informar a las personas que puedan ser grabadas antes de usarlo.

## Diseño y pruebas locales

[face.c](main/face.c) dibuja directamente en RGB565 a 480 × 480. Los ojos, el parpadeo, la mirada, los puntos de espera, el nivel de escucha y los tres indicadores de aprendizaje se calculan a partir del estado y del tiempo. Los siete PNG son capturas del mismo código. El panel circular recorta el área exterior. Las conexiones están en [GPIO.csv](../A2/KiCad/GPIO.csv).

```sh
sh test.sh
python3 -B host/render.py
```

Estas pruebas usan un compilador C11 y Python 3. Comprueban la captura simulada, el reconocimiento sintético y la generación gráfica. Se deben validar por separado los relojes, el nivel del audio, el reconocimiento de personas reales, el panel, Wi-Fi, HTTPS y el consumo de la placa.
