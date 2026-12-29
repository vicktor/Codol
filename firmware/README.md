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

El [bucle de control](main/main.c) toma bloques de 20 ms. El [detector de actividad](main/vad.c) conserva hasta 120 ms de audio inicial. La [activación local](ACTIVACION.md) compara características de voz por distancia temporal dinámica. El perfil se guarda en NVS. A partir de la versión 1.2 las plantillas son CKWS 2. Al actualizar, borra el perfil anterior y vuelve a grabar las tres tomas. Las plantillas son datos sensibles y la configuración de desarrollo no incluye cifrado de almacenamiento. Este mecanismo no identifica de forma segura al hablante.

El equipo mantiene activo el micrófono en espera. El modo de reposo apaga el panel. No se ha medido el gasto en batería. Con la opción de red desactivada, el flujo de pregunta devuelve un tono local. Con la opción activada, la aplicación envía la pregunta tras la activación, con un máximo de 8 s, y reproduce hasta 20 s de respuesta. Un fallo de conexión lleva al estado de error. Durante la consulta y la reproducción la pantalla sigue animada si está habilitada. La tarea principal deja en pausa los controles y el reconocimiento de voz hasta terminar.

## Voz por HTTPS, opcional

Configurar [el servidor](../relay/README.md) por separado. Tras probar el panel, habilitar CODOL_VOICE en menuconfig. Introducir SSID, clave Wi-Fi, URL HTTPS completa terminada en /voice y un token exclusivo del dispositivo de al menos 32 caracteres. Configurar el mismo secreto en CODOL_TOKEN en el servidor. La clave del proveedor pertenece exclusivamente al servidor. Se requiere hora sincronizada por SNTP y un certificado público de confianza. Mantener privados sdkconfig, binarios personalizados, volcados y grabaciones. Informar a las personas que puedan ser grabadas antes de usarlo.

## Animación durante la escucha, la consulta y la respuesta

Con `CONFIG_CODOL_PANEL_EXPERIMENTAL` activo, [main.c](main/main.c) crea una tarea gráfica en el segundo núcleo con 6 KiB de pila. La tarea principal enciende el panel, dibuja el primer cuadro de cada estado y cede la imagen durante la escucha, la consulta HTTPS y la reproducción. El lector I²S publica el nivel y la actividad de voz en una sola variable atómica. La tarea gráfica se detiene antes de cambiar de estado o apagar la pantalla. Solo la tarea principal maneja el táctil y el expansor I²C compartido por el panel y el amplificador.

| Estado | Señal que recibe el motor gráfico |
|---|---|
| Escucha y aprendizaje | Nivel del micrófono calculado por el detector de actividad en bloques de 20 ms |
| Consulta | Reloj del sistema en milisegundos, con nivel de audio a cero |
| Respuesta o tono local | Nivel digital del último bloque I²S transmitido, de 0 a 100 |

[audio.c](main/audio.c) mide la media del valor absoluto de 240 muestras del primer canal de salida cada 15 ms, después de la atenuación y los fundidos. Lee el bloque al terminar el envío por DMA para evitar que la imagen se adelante a las muestras en cola. El nivel llega a 100 con una media de 1600 unidades PCM. La presión sonora del altavoz requiere una medición aparte. Al finalizar se silencia el amplificador y se descarta la captura de la reproducción antes de volver a escuchar. Con el panel deshabilitado se omiten la tarea gráfica y el medidor de salida.

En banco, contrastar la animación con la señal I²S y el silencio entre frases, comprobar el retorno al saludo o al error, medir la pila libre y vigilar discontinuidades de captura. Verificar que el panel se apaga al entrar en reposo y que el equipo no se activa con su propia respuesta.

### Medir la fluidez en el ESP32-S3

La A2 y la BOX apuntan a **30 fps mientras hay voz**. Al entrar en escucha o respuesta se inicia una ventana rápida de 240 ms. Cada cuadro con habla detectada en el micrófono o nivel de salida superior a 1 sobre 100 prolonga esa ventana. En las pausas largas se baja a 10 fps. La siguiente actualización puede tardar hasta un periodo lento más el tiempo de dibujo y entrega. Durante la consulta se buscan 12,5 fps y durante el aprendizaje unos 16,7. La A2 sigue apagando el panel en reposo. La BOX mantiene su modo de espera atenuado.

El [reloj de la animación](main/frame_stats.h) programa inicios cada 33.333 µs en modo rápido. Descuenta el coste de cada cuadro y evita acumular trabajo atrasado. Si el dibujo y la entrega ocupan más de unos 26,7 ms, la siguiente espera deja un margen de un cuarto del tiempo empleado. En escucha y respuesta el límite protege los turnos de otras tareas. No mide ni garantiza el consumo.

La A2 prepara los cuadros completos fuera del barrido. En los cuadros consecutivos de voz escribe directamente en el borde del búfer RGB de ESP-IDF. Esto evita copiar 460.800 bytes por actualización. El controlador sigue sincronizando la caché y el LCD sigue leyendo la imagen. La BOX envía 63.168 píxeles por actualización del halo frente a 129.600 por cuadro completo. El primer cuadro tras cada cambio de estado sigue siendo completo.

Con la pantalla ya validada y activa, abre `idf.py monitor` y mantén una frase de varios segundos. Busca las líneas `halo` de los estados 2 (escucha), 4 (respuesta) y 5 (aprendizaje). Las ventanas duran unos dos segundos a partir de la primera entrega del estado.

| Campo | Qué comprobar |
|---|---|
| `fps` | Entregas por segundo, incluidas las pausas |
| `fps_voz`, `n_voz` | Frecuencia e intervalos en modo rápido, incluidos el arranque y la cola de 240 ms. Si el contador es cero, no hay muestra rápida |
| `dibujo_us`, `entrega_us` | Tiempo medio de dibujo y dentro del controlador, en microsegundos |
| `max_us` | Peor tiempo conjunto de dibujo y entrega en la ventana |

Verifica visualmente la estabilidad del borde, sobre todo con Wi-Fi y audio a la vez. Comprueba que se mantienen las primeras sílabas y que no hay discontinuidades. Los fps de entrega no incluyen una comprobación óptica del barrido. Para contrastar la autonomía con la referencia, sigue la [prueba de carga A/B](../A2/autonomia/HALO.md). Las medidas de fluidez, consumo y autonomía en hardware están pendientes.

## Diseño y pruebas locales

[face.c](main/face.c) dibuja directamente en RGB565 a 480 × 480. Los ojos, el parpadeo, la mirada, los puntos de espera, el nivel de escucha y los tres indicadores de aprendizaje se calculan a partir del estado y del tiempo. El halo de [aurora.h](main/aurora.h) responde a la entrada al escuchar y a la salida al hablar. El volumen modifica el brillo y la anchura del degradado. La escucha usa tonos fríos y la respuesta, tonos cálidos. Los siete PNG son capturas del mismo código. El panel circular recorta el área exterior. Las conexiones están en [GPIO.csv](../A2/KiCad/GPIO.csv).

```sh
sh test.sh
python3 -B host/render.py
```

Para añadir contenido durante la escucha o la respuesta, dibuja el fondo completo una vez con `face_draw`. Puedes mantener un círculo central de 344 píxeles de diámetro y refrescar solo los 68 píxeles exteriores con `face_draw_halo`. La prueba [test_halo.c](host/test_halo.c) comprueba que al volver al silencio se borra el resplandor anterior y se conservan los píxeles del centro. La BOX superpone su aviso de modo debajo del centro. Al actualizar el halo en la BOX, vuelve a dibujar el aviso antes de enviar el cuadro.

La [demo del halo](graficos/halo.mp4) reproduce nueve segundos con niveles simulados, sin sonido. Para generarla de nuevo con FFmpeg en un equipo little-endian, desde la carpeta de firmware, ejecuta lo siguiente.

```sh
tmp=$(mktemp -d)
cc -std=c11 -O2 -Imain host/halo_demo.c main/face.c -lm -o "$tmp/halo_demo"
"$tmp/halo_demo" | ffmpeg -y -f rawvideo -pixel_format rgb565le -video_size 480x480 -framerate 30 -i - -an -c:v libx264 -preset slow -crf 16 -pix_fmt yuv420p -movflags +faststart graficos/halo.mp4
```

Las pruebas del firmware usan un compilador C11 y Python 3. Comprueban la captura simulada, el reconocimiento sintético y la generación gráfica. Se deben validar por separado los relojes, el nivel del audio, el reconocimiento de personas reales, el panel, Wi-Fi, HTTPS y el consumo de la placa.
