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

## Levantar Còdol y los gestos de Pelusa

En batería, deja primero Còdol horizontal en una mesa con la pantalla hacia arriba. Levántalo e inclínalo hacia ti. El movimiento despierta al procesador y se comprueba la postura antes de encender el panel. El acelerómetro mide aceleración y orientación. Al subirlo completamente horizontal no puede distinguir de forma fiable la altura.

| Gesto | Resultado |
|---|---|
| Levantar e inclinar | Tras unos 320 ms en una inclinación estable de aproximadamente 32–80°, muestra a Pelusa y «TOCA PARA HABLAR» hasta 8 s. La vista previa mantiene apagados el audio y el Wi-Fi. |
| Tocar la pantalla | Desde reposo o con Pelusa visible, pide una consulta. Espera al tono. |
| Dos golpes cortos en la carcasa | Con Pelusa visible en espera, empieza una consulta. Da los golpes perpendiculares a la pantalla, separados entre 115 y 420 ms. No sirven para despertar desde reposo profundo. |
| Inclinar | En espera, Pelusa se inclina y se desplaza levemente. El halo y las letras se quedan en su sitio. |
| Agitar | Pelusa se enfada durante 2 s si está en espera. |
| Boca abajo | Interrumpe la captura. Tras 180 ms de postura mantenida se cierra el audio. En USB se ve a Pelusa dormida, en batería se apaga el panel. |
| Boca arriba | Una postura estable durante 320 ms permite volver a escuchar en USB. En batería vuelve al reposo. |
| Dejar en la mesa | En batería, al pasar de inclinada a horizontal durante unos 480 ms, se cierra la vista o se cancela la captura. En USB se conserva la escucha. |

El reconocimiento de gestos se ejecuta en espera y durante la captura. Una vez enviada una consulta, girar la placa no anula el envío ni interrumpe la reproducción en curso. El modo semidúplex descarta ese audio de entrada. Si falla el sensor, el toque y el USB siguen disponibles salvo que hubiera un silencio de privacidad pendiente de confirmar.

Puedes probarlo ahora en el [simulador de Mac](../prototipo/mac/) con **Simular movimientos**. Usa el mismo clasificador y las mismas transformaciones de Pelusa, con aceleraciones sintéticas. En esa pantalla el Mac no abre el micrófono.

### Consumo y validación del despertar

El [esquema de la 1.75C](https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75C/blob/82f19733b9480e1c5f4fd843e996497605f286be/hardware/schematic/ESP32-S3-Touch-AMOLED-1.75C-schematic.pdf) enlaza QMI_INT1 con GPIO21. El táctil sigue en GPIO11. Los dos están configurados como entradas de despertar EXT1 por nivel bajo. Se mantiene la comprobación de USB cada 4 s. Aprovecha ese arranque para comprobar también el indicador de movimiento retenido. Si INT1 queda bajo se omite esa entrada para evitar un bucle de reinicios. No se toca GPIO38, usado por la pantalla.

El [QMI8658C](https://files.waveshare.com/wiki/common/QMI8658C.pdf) se configura sin giroscopio. En reposo usa detección de movimiento a 11 Hz, umbral inicial de 150 mg y tres muestras de inhibición. En uso el acelerómetro funciona a 128 Hz. Tras varios movimientos descartados seguidos se suspende temporalmente el despertar por movimiento hasta 15 intervalos del temporizador, unos 60 s. Durante esa pausa se conserva el toque. El gasto típico de referencia del sensor a 11 Hz es 35 µA a 1,8 V y 25 °C según la tabla 14. La placa alimenta el sensor a 3,3 V. Hay que medir la placa completa, los arranques y el tiempo encendido.

Para poder comparar, cada compilación produce dos paquetes con el mismo instalador. **Codol-AMOLED-1.75C** incluye el despertar al levantar. **Codol-AMOLED-1.75C-solo-toque** mantiene los gestos en activo pero apaga la detección de movimiento en reposo. El archivo `perfil.txt` identifica cada paquete. Para compilar la segunda variante usa `idf.py -DCODOL_LIFT=OFF build`. Vuelve a activar la primera con `idf.py -DCODOL_LIFT=ON build`.

1. Mide los dos perfiles en la misma placa, a batería y en modo eco. Repite con la misma carga y temperatura, primero una hora en la mesa sin tocar y luego una hora con el mismo número de consultas y desplazamientos. Registra los mAh de cada periodo. Conserva la primera copia de fábrica al cambiar de paquete.
2. Prueba 20 levantamientos con inclinación, 20 desplazamientos horizontales, 20 toques desde reposo, un trayecto en el bolsillo y un minuto de vibraciones. Registra falsos encendidos, aciertos y tiempo hasta ver a Pelusa. Si el encendido tarda sistemáticamente unos 4 s, revisa INT1 y el cableado de tu revisión.
3. Para 72 h con 400 mAh utilizables, la suma del consumo de reposo y las interacciones debe quedar por debajo de 133,3 mAh diarios. Verifica el resultado con una descarga de uso real. No hay autonomía medida todavía.

La implementación de los gestos es propia. [bog.cool](https://github.com/mitcr006/bog.cool) usa la misma placa y ha servido para contrastar la orientación del sensor y las sacudidas.

## Primera instalación desde el Mac

1. Inicia sesión en GitHub. Abre la última [compilación correcta de la 1.75C](https://github.com/vicktor/Codol/actions/workflows/amoled175.yml). En **Artifacts** descarga **Codol-AMOLED-1.75C**. Descomprime el ZIP en una carpeta local y conserva juntos los tres binarios, los cuatro scripts, perfil.txt y SHA256.txt.
2. Necesitas Python 3, conexión para instalar esptool la primera vez y un cable USB-C de datos. Conecta solo esta placa y cierra cualquier monitor serie. Si la placa no entra en modo de programación, sigue las [instrucciones de Waveshare](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75C/ESP-IDF) para entrar en modo BOOT.
3. En Terminal escribe `cd `, arrastra la carpeta descomprimida sobre la ventana y pulsa Intro. Ejecuta `bash Instalar.command`. El script crea un entorno de Python privado del usuario en el Mac. No hace falta instalar ESP-IDF.
4. Para probar sin IA y con panel web elige **4**, que configura el Wi-Fi de 2,4 GHz y desactiva el puente de voz. Usa **2** para configurar Wi-Fi y voz con IA, **3** para actualizar conservando la configuración o **1** para borrar la red y dejar solo el eco local sin panel. Se conserva el perfil acústico compatible.
5. Comprueba la referencia y el puerto. Solo al escribir `INSTALAR` se autoriza al script a continuar. Antes de grabar comprueba las imágenes y guarda los 32 MB originales en `privado/original-<MAC>.bin` con su SHA-256. Puede tardar varios minutos. Conserva ambos archivos fuera del repositorio y evita sincronizarlos con carpetas públicas. El script reutiliza esa copia en la misma carpeta. Si cambias de carpeta, traslada también `privado/` para conservar la primera copia.
6. Espera al reinicio. Toca una vez, espera el tono y di «Buenos días». En modo local deberías oír tu propia voz y ver la boca sincronizada. Prueba después «Hola Còdol», espera el tono y haz una pregunta corta. El eco confirma el circuito de audio y no consume créditos.

Si hay varios puertos o ya tienes esptool 4.9.0 en un entorno Python, ejecuta `python3 instalar.py --port /dev/cu.usbmodemXXXX --eco` con el puerto correcto. Cambia `--eco` por `--wifi` para el panel sin IA o `--voz` para el panel con IA. Omite las tres opciones para conservar la configuración. El instalador comprueba el chip y la capacidad de la memoria. No puede distinguir automáticamente dos placas diferentes con el mismo ESP32-S3 y 32 MB.

### Voz con OpenAI o Gemini y acceso opcional a Empremta

Configura antes el [servidor de Còdol](https://github.com/vicktor/Codol/tree/main/relay) con su clave de proveedor, un token propio para el dispositivo y un proxy HTTPS con certificado válido. La dirección del servidor debe ser accesible desde la placa. `127.0.0.1` apuntaría a la propia placa.

Con la opción **2**, introduce el SSID de 2,4 GHz, la contraseña WPA2, la URL completa que termina en `/voice` y el token del puente de 32 a 128 caracteres. Las entradas no se muestran. Las claves de OpenAI, Gemini y Empremta se quedan en el servidor. El proveedor se cambia allí sin volver a instalar el firmware. La configuración de red y el token se guardan **sin cifrar en la flash**. Usa un token revocable y retíralo antes de compartir el dispositivo. Para borrar estos datos de Còdol usa la opción 1.

El [acceso personal](https://github.com/vicktor/Codol/tree/main/relay#consultar-empremta) está desactivado por defecto. Permite preguntar por correos y citas sincronizadas en una cuenta. Actívalo solo en un lugar privado. La frase de activación no identifica a la persona. Cualquiera cerca de la placa podría pedir y oír información personal. El panel web no gestiona estas credenciales.

La detección de frase es local. El turno posterior al tono se manda al servidor solo con IA configurada y puede tener coste. Una activación accidental también puede abrir ese turno. Toca para cancelarlo antes de terminar la frase. La placa muestra **ESCUCHO IA**, **CONSULTA IA** y **VOZ IA**. En modo local indica **ECO**. La Wi-Fi se activa para la consulta y se detiene después. Cada pregunta es independiente. El audio es mono a 16 kHz, con hasta 20 s de respuesta. El prototipo usa un canal de los micrófonos y descarta la entrada durante la reproducción para no activarse con su propia voz.

## Panel web y actualizaciones OTA

**Primera instalación obligatoria por USB**. El firmware anterior solo conocía una partición de aplicación. El instalador nuevo conserva la ubicación de esa aplicación, la configuración y los perfiles. Añade dos espacios de 6 MiB para actualizaciones, el selector de arranque y la clave pública de propietario. Reinstalar por USB selecciona la aplicación del kit y reinicia el selector OTA. Comprueba que la placa es la 1.75C de 32 MB y conserva la copia original.

### Abrir el panel

1. Configura la red con la opción **4** o **2** de `Instalar.command`. La opción **3** sirve si ya tiene red. Còdol y el navegador deben compartir una red local de confianza. El navegador puede estar en el móvil.
2. Alimenta Còdol por USB. Una vez en espera, mantén **BOOT** al menos 3 segundos y suéltalo. El dispositivo reinicia en modo de mantenimiento, con el micrófono y el asistente apagados. Si en lugar del PIN aparece **FALTA WIFI**, configura la red por USB.
3. Abre [http://codol.local](http://codol.local). Si tu red bloquea mDNS o hay otro Còdol, usa la IP indicada en la pantalla, con `http://` delante. Introduce el PIN de seis cifras y pulsa **Conectar**. Cinco fallos bloquean la sesión. Si cierras la pestaña sin salir o pierdes el PIN, toca la placa para salir y vuelve a entrar con BOOT.
4. Puedes cambiar el brillo, el volumen, los gestos y el despertar al levantar. El brillo cambia al guardar. Al volver al asistente se aplican los demás ajustes. El silencio boca abajo sigue disponible y el perfil solo toque no permite activar el levantamiento. El volumen cero silencia también el tono, así que espera el aviso en pantalla.
5. **Salir** en la web cierra el enlace y renueva el PIN. **Tocar la pantalla** de la placa cierra el mantenimiento y vuelve a Pelusa. Al desconectar USB o cumplirse 10 minutos se detienen el servidor, mDNS y el Wi-Fi del panel. En batería no se inicia el panel ni se consultan servidores de actualización. El consumo real se debe medir.

### Instalar una versión nueva sin cable de datos

1. Descarga y descomprime el kit de confianza para la 1.75C en el Mac usado para la primera instalación. En esa carpeta ejecuta `bash Firmar.command`. Verifica el origen, versión y huella mostrados y escribe `FIRMAR`. El script genera un único archivo `.codol`. No subas el ZIP, el cargador ni un binario suelto. El archivo de sumas permite detectar corrupción, pero no identifica por sí solo al autor del kit.
2. Abre el panel, elige el archivo y envíalo. La placa escribe por bloques en el espacio inactivo. Comprueba la firma de propietario, la cabecera ESP32-S3, el proyecto, la versión y la integridad de la aplicación. Admite reinstalar la misma versión. Rechaza versiones numéricas anteriores a la instalada.
3. Cuando veas **FIRMA VALIDA** en la placa comprueba la versión. Una pulsación breve de **BOOT** confirma el cambio. Para cancelar antes de confirmar usa el navegador o toca la pantalla. Mantén la alimentación durante la instalación. Al reiniciarse se cierra la web.
4. El primer arranque comprueba el gestor de energía, NVS, la PSRAM, el controlador táctil y una transferencia a la pantalla. Si falla antes de validar, el [cargador de ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/v5.4.2/esp32s3/api-reference/system/ota.html) permite recuperar la versión anterior al reiniciar. Este diagnóstico no prueba el altavoz, la IA ni la calidad del reconocimiento. Comprueba el número de versión abriendo el panel de nuevo. Si fuera necesario, reinstala el kit por USB.

**Comparar autonomía**. Los dos kits de una misma ejecución de GitHub Actions comparten número de versión. Puedes alternar por OTA entre el perfil con levantamiento y el de solo toque en cualquier orden. Si solo quieres desactivar el gesto, basta con cambiar el ajuste del panel en el perfil con levantamiento.

La clave privada P-256 se genera en el Mac en `~/Library/Application Support/Codol/ota/propietario.pem`. Conserva una copia privada y segura de esa carpeta. Solo la pública se carga en la placa. Nunca subas la privada a GitHub ni la envíes al navegador. Si se pierde, puedes volver a provisionar la placa por USB. El panel usa HTTP local sin cifrado. No abras puertos al exterior. El PIN y el token temporal limitan el acceso, y para seleccionar el firmware hacen falta la firma del propietario y la confirmación física. No se activan Secure Boot ni el cifrado de la flash. Las credenciales de Wi-Fi siguen guardadas en claro en la placa.

Para ensayar la operación sin hardware usa el [simulador de Mac](../prototipo/mac/#panel-web-y-actualizaciones-de-prueba). Antes de depender de la OTA, prueba en una placa de desarrollo la cancelación, la pérdida de USB durante el envío y la recuperación de un arranque fallido. No se ha realizado una actualización física todavía.

## Ver las animaciones en la placa

Con Pelusa en espera y el USB conectado, pulsa brevemente **BOOT** para avanzar por los 21 gestos y las 9 bocas. Hazlo después del arranque. Tras 6 segundos sin pulsar, vuelve la escena normal. La frase de activación y el toque directo siguen disponibles en la galería. En espera, los rótulos desaparecen a los 10 segundos para evitar texto fijo en la AMOLED. Pelusa sigue visible.

## Personalizar la activación en USB

El detector de serie reconoce ambas formas sin entrenamiento. Es un clasificador pequeño de la placa, diferente del modelo de Whisper del Mac. Si falla con tu voz puedes probar un perfil personal.

- Mantén pulsada la pantalla entre 2 y 5 segundos con el programa ya arrancado. Suelta y di la misma frase tras cada tono. Los tres puntos muestran el progreso. Evita mezclar «Còdol» y «Hola Còdol».
- Al completar tres tomas se guarda el perfil local en lugar del detector de serie. Una toma rechazada se repite. Un toque breve cancela el entrenamiento y recupera el perfil anterior. El perfil guarda características acústicas, sin grabaciones completas.
- Mantén pulsada la pantalla durante 7 segundos y suelta para eliminar el perfil personal y volver a las dos frases del detector de serie. El ajuste de Wi-Fi se conserva.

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
