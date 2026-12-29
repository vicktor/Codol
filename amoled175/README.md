# Còdol · Waveshare ESP32-S3-Touch-AMOLED-1.75C

Firmware de prototipo para la **1.75C de 32 MB de flash y 8 MB de PSRAM**. Las referencias [33691 y 33692](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75C) llevan la misma placa. Solo la primera incluye batería. Comprueba la «C» de la referencia en el aparato antes de instalar. La BOX, la A2 y otras pantallas redondas tienen conexiones diferentes.

**Estado de validación** · Las pruebas automatizadas se ejecutan sin placa. Queda probar en la unidad real el encendido, la interrupción del táctil, los códecs, la voz, el enlace HTTPS, la fluidez y el consumo. Guarda la copia de fábrica.

| Situación | Qué hace Pelusa |
|---|---|
| USB conectado, incluso con la batería llena | Saluda, respira y parpadea. Espera «Hola Còdol», «Còdol» o un toque. No se duerme por inactividad. |
| Solo batería | Apaga el panel, detiene el audio y entra en reposo profundo. Un toque despierta la placa y abre una consulta sin frase previa. Espera el tono antes de hablar. |
| Consulta | Escucha hasta una pausa o un máximo de 8 s de audio. Sin voz durante 8 s cancela el turno. Un toque mientras escucha también cancela. |
| Respuesta | Anima el halo y estima las nueve formas de la boca a partir del audio que llega al altavoz. No acepta interrupciones por voz durante el envío y la reproducción. Al terminar vuelve a escuchar en USB o se duerme en batería. |
| Cambio de alimentación | Al quitar el cable deja la escucha de fondo y permite terminar una consulta ya iniciada. En reposo comprueba la alimentación cada 4 s. Al conectar el cable puede tardar ese intervalo más el arranque en aparecer. |

## Primera instalación desde el Mac

1. Inicia sesión en GitHub. Abre la última [compilación correcta de la 1.75C](https://github.com/vicktor/Codol/actions/workflows/amoled175.yml). En **Artifacts** descarga **Codol-AMOLED-1.75C**. Descomprime el ZIP en una carpeta local y conserva juntos los tres binarios, los dos scripts y SHA256.txt.
2. Necesitas Python 3, conexión para instalar esptool la primera vez y un cable USB-C de datos. Conecta solo esta placa y cierra cualquier monitor serie. Si la placa no entra en modo de programación, sigue las [instrucciones de Waveshare](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75C/ESP-IDF) para entrar en modo BOOT.
3. En Terminal escribe `cd `, arrastra la carpeta descomprimida sobre la ventana y pulsa Intro. Ejecuta `bash Instalar.command`. El script crea un entorno de Python privado del usuario en el Mac. No hace falta instalar ESP-IDF.
4. Elige **1** para la primera prueba con eco local, **2** para configurar IA o **3** para actualizar sin cambiar la configuración. La opción 1 elimina los datos de conexión de Còdol. Las tres conservan el perfil acústico si ya existe y es compatible.
5. Comprueba la referencia y el puerto. Solo al escribir `INSTALAR` se autoriza al script a continuar. Antes de grabar comprueba las imágenes y guarda los 32 MB originales en `privado/original-<MAC>.bin` con su SHA-256. Puede tardar varios minutos. Conserva ambos archivos fuera del repositorio y evita sincronizarlos con carpetas públicas. El script reutiliza esa copia en la misma carpeta. Si cambias de carpeta, traslada también `privado/` para conservar la primera copia.
6. Espera al reinicio. Toca una vez, espera el tono y di «Buenos días». En modo local deberías oír tu propia voz y ver la boca sincronizada. Prueba después «Hola Còdol», espera el tono y haz una pregunta corta. El eco confirma el circuito de audio y no consume créditos.

Si hay varios puertos o ya tienes esptool 4.9.0 en un entorno Python, ejecuta `python3 instalar.py --port /dev/cu.usbmodemXXXX --eco` con el puerto correcto. Cambia `--eco` por `--voz` para la IA, u omite ambos para conservar la configuración. El instalador comprueba el chip y la capacidad de la memoria. No puede distinguir automáticamente dos placas diferentes con el mismo ESP32-S3 y 32 MB.

### Usar OpenAI

Configura antes el [servidor de Còdol](https://github.com/vicktor/Codol/tree/main/relay) con su clave de proveedor, un token propio para el dispositivo y un proxy HTTPS con certificado válido. La dirección del servidor debe ser accesible desde la placa. `127.0.0.1` apuntaría a la propia placa.

Con la opción **2**, introduce el SSID de 2,4 GHz, la contraseña WPA2, la URL completa que termina en `/voice` y el token del puente de 32 a 128 caracteres. Las entradas no se muestran. La clave de OpenAI se queda en el servidor. No introduzcas esa clave en la placa. La configuración de red y el token se guardan **sin cifrar en la flash**. Usa un token revocable y retíralo antes de compartir el dispositivo. Para borrar estos datos de Còdol usa la opción 1.

La detección de frase es local. El turno posterior al tono se manda al servidor solo con IA configurada y puede tener coste. Una activación accidental también puede abrir ese turno. Toca para cancelarlo antes de terminar la frase. La placa muestra **ESCUCHO IA**, **CONSULTA IA** y **VOZ IA**. En modo local indica **ECO**. La Wi-Fi se activa para la consulta y se detiene después. Cada pregunta es independiente. El audio es mono a 16 kHz, con hasta 20 s de respuesta. El prototipo usa un canal de los micrófonos y descarta la entrada durante la reproducción para no activarse con su propia voz.

## Ver las animaciones en la placa

Con Pelusa en espera y el USB conectado, pulsa brevemente **BOOT** para avanzar por los 21 gestos y las 9 bocas. Hazlo después del arranque. Tras 6 segundos sin pulsar, vuelve la escena normal. La frase de activación y el toque directo siguen disponibles en la galería. En espera, los rótulos desaparecen a los 10 segundos para evitar texto fijo en la AMOLED. Pelusa sigue visible.

## Personalizar la activación en USB

El detector de serie reconoce ambas formas sin entrenamiento. Es un clasificador pequeño de la placa, diferente del modelo de Whisper del Mac. Si falla con tu voz puedes probar un perfil personal.

- Mantén pulsada la pantalla o BOOT entre 2 y 5 segundos con el programa ya arrancado. Suelta y di la misma frase tras cada tono. Los tres puntos muestran el progreso. Evita mezclar «Còdol» y «Hola Còdol».
- Al completar tres tomas se guarda el perfil local en lugar del detector de serie. Una toma rechazada se repite. Un toque breve cancela el entrenamiento y recupera el perfil anterior. El perfil guarda características acústicas, sin grabaciones completas.
- Mantén pulsado durante 7 segundos y suelta para eliminar el perfil personal y volver a las dos frases del detector de serie. El ajuste de Wi-Fi se conserva.

## Pruebas que faltan en la placa

1. Comprueba primero la respuesta táctil, el tono y el eco. Verifica que la imagen aparece centrada y sin franjas. Con USB, espera más de un minuto para confirmar que Pelusa sigue visible.
2. Con la batería original instalada según Waveshare, quita el USB. Tras apagarse la pantalla, prueba veinte toques separados y cuenta los que abren una consulta al primer toque. Espera el tono antes de hablar. Prueba también el retorno a USB sin tocar la pantalla.
3. Haz veinte pruebas de cada frase y deja el dispositivo junto a una conversación en modo eco para contar falsas activaciones. Anota distancia, ruido y tipo de perfil. El registro serie muestra el detector, su puntuación y la decisión.
4. Con voz de varios segundos, revisa `fps_voz`, `dibujo_us` y `entrega_us` en el registro. Se solicitan 30 fps en voz y 10 en pausa. Un cuadro de 466 × 466 tiene 217.156 píxeles. La actualización del halo usa 103.960, un 48 %. La cadencia real depende de la placa.
5. Mide el consumo en el lado de la batería durante varios ciclos completos, incluidos los arranques de comprobación y el uso de voz. Una batería nominal de 500 mAh exigiría como máximo **6,94 mA de media** para 72 h ideales, o **5,56 mA** utilizando el 80 %. El consumo y la autonomía aún no se han medido. No se modifican los ajustes de carga.

## Desarrollo

[Conexiones y ejemplos originales de Waveshare](https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75C/tree/82f19733b9480e1c5f4fd843e996497605f286be). La aplicación usa ESP-IDF 5.4.2 y esp_codec_dev 1.5.4. I²C en SDA 15 y SCL 14, CO5300 por QSPI a 40 MHz, CST9217 con interrupción en GPIO11, AXP2101 para detectar VBUS, ES7210 y ES8311 por I²S. El temporizador de reposo comprueba VBUS antes de iniciar la pantalla, audio, red o almacenamiento de perfiles. El firmware no utiliza el indicador de carga como sustituto del cable.

Desde la raíz del repositorio, con ESP-IDF activado, puedes comprobar y compilar sin conectar un dispositivo.

```sh
sh amoled175/test.sh
sh firmware/test.sh
cd amoled175
idf.py set-target esp32s3
idf.py build
```

La [compilación automatizada](https://github.com/vicktor/Codol/blob/main/.github/workflows/amoled175.yml) prepara las imágenes separadas, las sumas SHA-256 y el instalador. Arranque en 0x0, tabla en 0x8000, aplicación en 0x10000, credenciales en 0x610000 y NVS en 0x620000. La escritura normal de los tres binarios evita sobrescribir la configuración. El test largo de la PSRAM al arranque está desactivado para los despertares periódicos. Puede activarse con `CONFIG_SPIRAM_MEMTEST=y` para el diagnóstico.

### Comprobación sintética del detector de serie

Se entrenó una red cuantizada de 256 entradas, 48 unidades ocultas y tres salidas con 2.399 segmentos válidos de 2.400 sintéticos. Se evalúa el código C con las otras voces reservadas. La tabla describe clips individuales ya segmentados. No mide falsas activaciones por hora ni la fiabilidad de los micrófonos reales.

| Frase real | Detectó Hola Còdol | Detectó Còdol | Sin activación |
|---|---:|---:|---:|
| Hola Còdol | 105 | 0 | 15 |
| Còdol | 0 | 98 | 22 |
| Otras palabras y frases | 4 | 2 | 234 |

Para repetirlo desde la raíz, instala NumPy y espeakng-loader 0.2.4 en un entorno de trabajo. Usa carpetas vacías y separadas. El paso de entrenamiento regenera `main/model175.inc`. Para evaluar solo los pesos publicados, omite los dos primeros comandos.

```sh
python3 -B pruebas/frases_base.py /tmp/codol/train
python3 -B amoled175/entrenar.py /tmp/codol/train
python3 -B pruebas/frases_base.py /tmp/codol/test --examen
python3 -B amoled175/entrenar.py /tmp/codol/test --examen
```
