# Firmware Còdol A2

Aplicación de banco para ESP32-S3-WROOM-1U-N8R8. La consola usa USB Serial/JTAG porque GPIO43 y GPIO44 forman parte del bus RGB. La configuración de partida usa flash de 8 MB, PSRAM octal, captura I²S a 16 kHz, detector acústico D1 y detección local de frase. La pantalla experimental y el envío de audio por red quedan desactivados de fábrica.

![Pelusa saluda, escucha, piensa y habla](graficos/expresiones.png)

## Compilar

Con [ESP-IDF v5.4.2 para ESP32-S3](https://docs.espressif.com/projects/esp-idf/en/v5.4.2/esp32s3/get-started/index.html) instalado, ejecutar desde esta carpeta en una terminal con el entorno de Espressif activo. En una copia nueva se usan los valores de [sdkconfig.defaults](sdkconfig.defaults).

```sh
idf.py set-target esp32s3
idf.py menuconfig
idf.py build
```

Pelusa v2 necesita la [tabla de particiones](partitions.csv) compartida por los dos proyectos. La aplicación pasa de 1.500 KiB a 6 MiB. Se conservan las posiciones y tamaños de NVS y PHY y el inicio de la aplicación en `0x10000`. Si ya existe un `sdkconfig`, elige **Partition Table → Custom partition table CSV** y usa `partitions.csv`. Comprueba con `idf.py partition-table` que `factory` mide `0x600000`. En el primer cambio usa `flash` para escribir también la tabla. No hace falta borrar NVS.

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

La A2 prepara los cuadros completos fuera del barrido. En los cuadros consecutivos de voz actualiza el halo y las partes de Pelusa que cambian en el búfer RGB de ESP-IDF. Esto evita copiar 460.800 bytes por actualización. El controlador sigue sincronizando la caché y el LCD sigue leyendo la imagen. La BOX envía 63.168 píxeles por actualización del halo frente a 129.600 por cuadro completo. El primer cuadro tras cada cambio de estado sigue siendo completo.

Con la pantalla ya validada y activa, abre `idf.py monitor` y mantén una frase de varios segundos. Busca las líneas `halo` de los estados 2 (escucha), 4 (respuesta) y 5 (aprendizaje). Las ventanas duran unos dos segundos a partir de la primera entrega del estado.

| Campo | Qué comprobar |
|---|---|
| `fps` | Entregas por segundo, incluidas las pausas |
| `fps_voz`, `n_voz` | Frecuencia e intervalos en modo rápido, incluidos el arranque y la cola de 240 ms. Si el contador es cero, no hay muestra rápida |
| `dibujo_us`, `entrega_us` | Tiempo medio de dibujo y dentro del controlador, en microsegundos |
| `max_us` | Peor tiempo conjunto de dibujo y entrega en la ventana |

Verifica visualmente la estabilidad del borde, sobre todo con Wi-Fi y audio a la vez. Comprueba que se mantienen las primeras sílabas y que no hay discontinuidades. Los fps de entrega no incluyen una comprobación óptica del barrido. Para contrastar la autonomía con la referencia, sigue la [prueba de carga A/B](../A2/autonomia/HALO.md). Las medidas de fluidez, consumo y autonomía en hardware están pendientes.

## Pelusa v2

El [motor en C](main/face.c) comparte los mismos gráficos con el simulador y las dos placas. Dibuja en RGB565 sobre negro a 480 × 480. La mascota ocupa 180 × 180 desde (150, 150). Se desplaza 16 píxeles hacia abajo con un rótulo superior y hacia arriba con el aviso inferior. Si hay contenido a ambos lados, vuelve al centro. En la BOX, el cuadro se adapta a 360 × 360 y el dispositivo añade un aviso de modo.

| Estado | Qué hace Pelusa |
|---|---|
| Lista | Saluda una vez, respira en ciclos de 3,2 s y parpadea durante 280 ms después de una o dos respiraciones. |
| Escucha | Hace el gesto de activación y acerca la mano a la oreja. El halo frío sigue la entrada. |
| Pensando | Mira hacia arriba y repite el gesto mientras espera. |
| Respuesta | Mantiene la pose frontal y abre la boca según la salida. El halo usa tonos cálidos. |
| Aprendizaje | Inclina la cabeza. Los tres puntos indican las tomas guardadas. |
| Error | Expresa duda y pide repetir. |
| Descanso | Cierra los ojos y alterna dos poses en el simulador y en la BOX atenuada. La A2 apaga la pantalla inmediatamente. |

Los tiempos se cuentan desde el inicio de cada estado. Ningún gesto retrasa la captura o la reproducción. El [visor local](graficos/pelusa/Pelusa-visor.html) y el selector **21 gestos** del [Mac](../prototipo/mac/) permiten ensayar las 21 secuencias. Los gestos de calendario, correo, búsqueda y celebración son recursos gráficos. La versión actual carece de conexiones a esos servicios.

En la [prueba con voz sintética](graficos/Pelusa-voz.mp4) aparecen las nueve bocas. El [analizador de audio](main/viseme.c) estima un visema, la forma visible de la boca, cada vez que se dibuja la respuesta. Trabaja sobre PCM mono de 16 kHz. Para las vocales estima las dos primeras resonancias con predicción lineal. Distingue cierre (0), dos aperturas genéricas (1 y 2), A, E, I, O y U (3 a 7) y fricción labial aproximada (8). Usa aperturas genéricas si la señal es ambigua. El resultado depende de la voz y del contexto de cada sonido.

El Mac centra la ventana de 50 ms en el tiempo de reproducción. En A2 y BOX el [medidor de salida](main/output_meter.h) conserva hasta 128 ms del audio enviado por I2S en un búfer circular de 4096 bytes más tres contadores. El callback copia muestras y estima el nivel con enteros. La tarea de pantalla analiza las últimas 800 muestras durante la respuesta. Al parar se descarta la ventana. Queda por medir en placa el retardo audiovisual, la carga y el consumo de esta versión.

La función `face_draw_mouth` admite los nueve índices en la postura frontal. Cada parche de 32 × 28 reemplaza la boca anterior y el pelo que la rodea en (224, 238).

[El halo](main/aurora.h) preserva un disco central de 344 píxeles de diámetro. Durante la escucha y la respuesta, [frame_render_with_mouth](main/frame_stats.h) indica si hay que actualizar todo, solo el borde, el borde con la boca o el borde con la postura. El primer cuadro tras cada transición es completo. Las pruebas comparan 400 cuadros con un redibujado completo y comprueban las posiciones del texto y la mascota.

### Recursos y pruebas locales

Los [21 atlas transparentes](graficos/pelusa/atlas/) y [sus secuencias](graficos/pelusa/animaciones.json) contienen 89 fotogramas. El empaquetador compone sobre negro, recorta los márgenes de cada fila y conserva una sola base para las nueve bocas. Los datos de píxel suman 2.866.842 bytes en flash, aparte de punteros y tiempos. Los [archivos generados](main/pelusa/) ya están en el proyecto. El dispositivo evita decodificar PNG o abrir ficheros durante la animación.

Desde `firmware`, usa Node.js y FFmpeg solo para regenerar o verificar los datos. Tras cambiar los atlas o tiempos, ejecuta el primer comando sin `--check` y revisa las secuencias del visor.

```sh
node host/pack_pelusa.mjs --check
sh test.sh
python3 -B host/render.py
```

La [demo de Pelusa](graficos/Pelusa.mp4) reproduce doce segundos con niveles simulados y sin sonido. Para generarla con FFmpeg en un equipo little-endian, ejecuta desde esta carpeta los siguientes comandos.

```sh
tmp=$(mktemp -d)
cc -std=c11 -O2 -Imain host/halo_demo.c main/face.c -lm -o "$tmp/halo_demo"
"$tmp/halo_demo" | ffmpeg -y -f rawvideo -pixel_format rgb565le -video_size 480x480 -framerate 30 -i - -an -c:v libx264 -preset slow -crf 16 -pix_fmt yuv420p -movflags +faststart graficos/Pelusa.mp4
```

Las pruebas del firmware usan un compilador C11 y Python 3. Comprueban la captura simulada, el reconocimiento sintético y la generación gráfica. Se deben validar por separado los relojes, el nivel del audio, el reconocimiento de personas reales, el panel, Wi-Fi, HTTPS y el consumo de la placa.
