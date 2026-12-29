# Còdol a dos velocidades de refresco

El [vídeo comparativo](Codol-halo.mp4) muestra nueve segundos sin sonido. El borde azul responde a la voz entrante durante la primera mitad. La segunda mitad usa los tonos cálidos de la respuesta. Las dos vistas usan el mismo dibujo RGB565 de 480 × 480 y la misma curva de volumen sintético.

La imagen de la izquierda se genera 30 veces por segundo con el suavizado del simulador de Mac. La derecha usa el [filtro del firmware](../../firmware/main/frame_stats.h) y se actualiza cada 60 ms, el objetivo anterior de escucha en el ESP32-S3 con la versión 1.2.4. El firmware actual busca 30 fps con voz en ambas placas. El vídeo se codifica a 60 fps y mantiene cada imagen hasta la siguiente actualización. La comparación aísla el movimiento del halo. Quedan fuera el reescalado y el aviso de la BOX, los tiempos de transferencia, el brillo del LCD y la carga del resto del firmware. La [medición en placa](../../firmware/README.md#medir-la-fluidez-en-el-esp32-s3) sigue pendiente.

## Reproducir la prueba

Para repetir el vídeo original sin mascota, usa una copia de la [revisión anterior a Pelusa](https://github.com/vicktor/Codol/tree/24c30d583ecbe7cfedfda47c485f873b39ac399d). La [demo actual](../../firmware/graficos/Pelusa.mp4) muestra el motor con Pelusa.

En macOS, con las herramientas de línea de comandos de Xcode y FFmpeg, ejecuta desde la raíz del proyecto lo siguiente.

```sh
tmp=$(mktemp -d)
clang -O2 -Wall -fobjc-arc -framework AppKit -Ifirmware/main firmware/main/face.c pruebas/halo/compara.m -o "$tmp/compara"
"$tmp/compara" | ffmpeg -y -f rawvideo -pixel_format rgba -video_size 1200x700 -framerate 60 -i - -an -c:v libx264 -preset slow -crf 19 -pix_fmt yuv420p -movflags +faststart pruebas/halo/Codol-halo.mp4
```
