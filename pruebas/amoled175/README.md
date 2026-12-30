# Còdol 1.75C · Ensayos sin placa

[Volver al firmware y la instalación](../../amoled175/README.md)

![Ocho vistas del firmware 1.75C](Pelusa-175.png)

Primera fila de izquierda a derecha, saludo, escucha, espera de la respuesta y reproducción. Segunda fila, aprendizaje, reintento, espera en USB sin rótulos y felicitación. Se ha usado el código C del motor, el mapa de píxeles de la 1.75C y un recorte circular. Se muestra cada panel a la mitad del tamaño de píxel. El color y el brillo físicos siguen pendientes de comprobar.

## Tiempo y avisos de Android

![Vistas de la pantalla de la 1.75C](Codol-Android.png)

Desde la raíz, ejecuta `bash pruebas/amoled175/tiempo.sh` para generar `pruebas/amoled175/build/Tiempo-Codol-175.mp4`. Requiere un compilador C11 y ffmpeg con libx264. Usa el cálculo RGB565, el escalado y las franjas de transferencia del panel de 466 × 466. Las siete escenas de muestra se codifican a 15 fps. La captura no mide la velocidad del ESP32-S3.

`bash pruebas/amoled175/interop.sh` genera 1.000 partes de tiempo, 2.000 avisos sintéticos y 1.000 cancelaciones con el código Kotlin de [Mi Còdol](../../android/). Pasa los bytes directamente al receptor C de la placa con ASan y UBSan. Comprueba los campos, los límites, la ocultación de la aplicación con el teléfono bloqueado y el paso por cero del reloj. Requiere JDK 17 o posterior, kotlinc y Android SDK 36. Admite JAVA_HOME, KOTLINC y ANDROID_HOME. La prueba simula el transporte y deja pendientes el emparejamiento, las latencias de radio y el consumo reales.

## Activación en flujo continuo

El ensayo toma los 480 clips sintéticos reservados de [frases_base.py](../frases_base.py). Conserva entre clips el mismo detector de actividad vocal del firmware. Cada fragmento ocupa una ventana de 4 s con 1 s inicial de silencio digital y silencio al final. El código recibe bloques de 20 ms y vuelve a localizar los límites de la frase. Cada ventana produjo un único segmento. Este ensayo usa las mismas voces que [la prueba con cortes preparados](../../amoled175/README.md#comprobación-sintética-del-detector-de-serie).

| Entrada real | Detectó Hola Còdol | Detectó Còdol | Sin activación |
|---|---:|---:|---:|
| Hola Còdol | 95 | 0 | 25 |
| Còdol | 0 | 89 | 31 |
| Otra frase | 2 | 3 | 235 |

Con el detector de actividad se activaron 184 de 240 frases objetivo (76,7 %) y 5 de 240 negativas (2,1 %). Con los cortes preparados fueron 203 de 240 y 6 de 240. La diferencia indica sensibilidad a los límites del audio. No son mediciones de una habitación ni de la voz del usuario. La prueba no usa altavoces, micrófonos ni llamadas al proveedor. En batería, el toque evita esta etapa de clasificación.

## Repetir desde la raíz

El primer comando necesita una carpeta de destino vacía. Omítelo si ya tienes los 480 clips en ella. Necesitas un compilador C, NumPy y espeakng-loader 0.2.4 para generar los clips.

```sh
python3 -B pruebas/frases_base.py /tmp/codol/test --examen
cc -std=c11 -O2 -DCODOL_KWS_EMBEDDED -Iamoled175/main -Ifirmware/main \
    pruebas/amoled175/flujo.c amoled175/main/wake175.c firmware/main/kws.c \
    firmware/main/vad.c -lm -o /tmp/codol-flujo
/tmp/codol-flujo /tmp/codol/test/*.s16
cc -std=c11 -O2 -Iamoled175/main -Ifirmware/main \
    pruebas/amoled175/vistas.c firmware/main/face.c -lm -o /tmp/codol-vistas
/tmp/codol-vistas | python3 -B pruebas/amoled175/vistas.py > /tmp/Pelusa-175.png
```
