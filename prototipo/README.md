# Còdol · Banco de interacción

**Al actualizar a la versión 1.2** borra el perfil anterior y repite las tres tomas. El detector comparte con el Mac las nuevas [plantillas CKWS 2](../firmware/ACTIVACION.md). El dibujo se adapta a los 360 × 360 píxeles de la BOX. Las correcciones manuales de frase se prueban solo en el simulador.

Esta variante de desarrollo está pensada para ensayar el tacto, las expresiones, la activación local y el diálogo de voz antes de fabricar la A2. Se compila como proyecto separado. **Pendiente de pruebas con la placa física.**

## Hardware previsto

[Waveshare ESP32-S3-Touch-LCD-1.85C-BOX, Rev 2.0](https://docs.waveshare.com/ESP32-S3-Touch-LCD-1.85C). Confirmar la etiqueta V2 de la caja o la indicación Rev2.0 del programa de fábrica **antes** de instalar nada. La V1 usa un sistema de sonido distinto. Comprobar que incluye caja y altavoz. Para las pruebas de mesa usar USB-C de datos. Conservar el firmware de recuperación del fabricante.

La referencia de la BOX con altavoz y batería es **30684**. La **30685** incluye la caja acústica sin batería. La **30683** es la versión básica. La referencia por sí sola no identifica la revisión. Para la BOX, confirmar **ES7210 y ES8311** en la ficha y **V2** en el equipo. Consultar [las diferencias de audio](https://docs.waveshare.com/ESP32-S3-Touch-LCD-1.85C) y [las variantes del kit](https://openelab.io/es/products/waveshare-esp32-s3-1-85-round-lcd).

Abre [Comparar.html](Comparar.html) desde el proyecto descargado para ver a Pelusa en la AMOLED de 1,75″ (466 × 466), la BOX de 1,85″ (360 × 360) y la A2 de 2,1″ (480 × 480). El modo **Tamaño real** necesita una regla para ajustar la línea de 50 mm. El comparador usa el círculo interior de 43,76 mm del plano de la AMOLED y las diagonales nominales de los otros dos paneles.

**[Firmware específico para la AMOLED](../amoled175/README.md).** La [Waveshare ESP32-S3-Touch-AMOLED-1.75C](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75C) integra dos micrófonos y altavoz en una carcasa de aluminio de 55 mm de diámetro y 15,05 mm de grosor. La [33691](https://www.waveshare.com/esp32-s3-touch-amoled-1.75c.htm?sku=33691) incluye batería. La 33692 se vende sin ella. [BerryBase](https://b2b.berrybase.de/Dev-Boards/ESP8266-/-ESP32-/-D1-Mini/Module/Waveshare-ESP32-S3-Touch-AMOLED-Display-175-466x466-WLAN-Bluetooth-5-KI-Audio-I2C-QSPI/) indica 500 mAh y 3,7 V para la 33691. Para 72 horas con toda la capacidad nominal haría falta una media de 6,94 mA o menos en la batería. Falta medir el consumo real.

**No grabes el firmware de la BOX ni el de la A2 en la AMOLED.** Comparte los chips de audio ES7210 y ES8311 con la BOX V2. La versión 1.75C tiene controladores específicos para el CO5300, el CST9217 y el AXP2101. Falta validarlos en la placa. Waveshare publica [ejemplos con ESP-IDF](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75C/ESP-IDF).

### Firmware de la BOX V2

El [flujo de compilación](https://github.com/vicktor/Codol/actions/workflows/prototipo.yml) genera un paquete **Codol-BOX-V2-Eco** en el apartado Artifacts de cada ejecución correcta. Incluye la imagen combinada y su SHA-256. Para descargarla inicia sesión en GitHub. Este paquete sirve para probar el tacto, Pelusa, el micrófono, la reproducción y una frase entrenada. La actualización completa puede borrar las tomas de la memoria de la BOX. Conserva una copia de fábrica antes de grabar. Para conversar con IA usa la compilación privada del apartado de compilación. **IA Mac** y sus correcciones se ejecutan exclusivamente en el ordenador.

| Prueba | Qué se comparte con la A2 |
|---|---|
| Animación | [Pelusa v2](../firmware/README.md#pelusa-v2) con siete estados de conversación y 21 gestos disponibles. La BOX adapta 480 × 480 a 360 × 360 y añade el modo de voz. |
| Audio | Mismo PCM mono de 16 kHz, detector de voz y comparación de tres tomas. La BOX usa ES7210 y ES8311, con MIC1 y reproducción por turnos. |
| Diálogo | Misma petición HTTPS y [servidor opcional](../relay/README.md). Cada consulta es independiente. |
| Hardware | El panel, el amplificador, la geometría, los micrófonos y la alimentación son diferentes. El consumo, la acústica, la seguridad de carga y el encaje de la A2 se comprueban en la A2. |

## Uso

1. **ECO LOCAL** es el modo predeterminado. Tocar y soltar, esperar el tono, hablar y guardar silencio. El dispositivo reproduce la frase. El volumen mueve el halo y el [análisis del audio enviado al altavoz](../firmware/README.md#pelusa-v2) elige una de las nueve bocas de Pelusa. No usa wifi ni envía grabaciones.
2. Mantener pulsada la pantalla unos dos segundos y soltar. Repetir una frase breve tras cada uno de los tres tonos. Solo se guardan las plantillas en la memoria del equipo. Las tomas válidas duran de 0,30 a 2 segundos. Para borrar las tres, mantener pulsado siete segundos y soltar. BOOT permite el mismo control una vez arrancado.
3. Tras el aprendizaje, pronunciar la frase y esperar al tono para la consulta. También se puede tocar la pantalla. Un toque durante la escucha la cancela. La cara se atenúa en espera. El detector local sigue funcionando con las tres tomas.
4. **VOZ A IA** requiere la configuración privada descrita abajo. Tras la activación, la consulta se envía al servidor. Mientras espera, Còdol sigue animado. La respuesta por el altavoz está generada por IA. Un fallo muestra una cara de error y permite reintentar. No hay escucha simultánea durante la reproducción.

## Compilación

Desde este directorio, con ESP-IDF 5.4.2 activo y un ordenador con acceso a los componentes de Espressif, ejecutar primero las pruebas y compilar. El firmware de la A2 es incompatible con la BOX.

```sh
sh test.sh
idf.py set-target esp32s3
idf.py build
```

La [tabla de particiones](../firmware/partitions.csv) compartida amplía `factory` a 6 MiB para Pelusa v2. Con un `sdkconfig` anterior selecciona **Partition Table → Custom partition table CSV**, ruta `../firmware/partitions.csv`. Comprueba con `idf.py partition-table` que `factory` empieza en `0x10000` y mide `0x600000`. Usa `flash` para actualizar también la tabla.

Para voz por red, configurar **Codol BOX Rev2.0** en `idf.py menuconfig`. Introducir wifi, URL HTTPS terminada en /voice y token propio del dispositivo. Guardar y volver a compilar. Nunca publicar sdkconfig, binarios personalizados ni credenciales. La clave del proveedor solo se usa en el servidor.

Una vez confirmada la revisión y guardada una copia recuperable del firmware de fábrica, conectar únicamente la placa de prueba y ejecutar `idf.py -p "$PUERTO" flash monitor` con PUERTO definido para la BOX. La programación reemplaza la aplicación instalada. Revisar por USB el [identificador del panel](PANEL.md) y la detección de los dos códecs antes de evaluar el sonido.

Para [medir la fluidez del halo](../firmware/README.md#medir-la-fluidez-en-el-esp32-s3), busca `halo` en la consola durante una frase de más de dos segundos. La BOX apunta a 30 fps en la escucha y la respuesta con voz, y 10 fps en las pausas. El tiempo de entrega incluye la conversión a 360 × 360 y el envío al panel. En cuadros consecutivos del halo, [22 ventanas](main/panel.h) cubren el borde y el aviso de modo. Se envían 126.336 bytes de píxeles frente a los 259.200 del cuadro completo. Cuando cambia la boca se suma una ventana de 24 × 22 y se envían 127.392 bytes en total. Una nueva postura añade cinco franjas y se envían 165.504 bytes en total. Se mantiene el mismo búfer de transferencia. El primer cuadro de cada estado se envía entero. En los dos paneles admitidos hay que verificar que no quedan restos al bajar el volumen, volver al saludo o apagar el equipo.

## Criterios para enseñar el prototipo

- Comprobar arranque en frío, primera imagen, color y orientación. Hacer diez toques cortos y verificar una única reacción por toque, también al salir del reposo.
- Grabar y reproducir diez frases en silencio y con ruido habitual. Comprobar que no corta el principio, que se entiende y que no se activa con su propia voz.
- Aprender tres veces, reiniciar, medir aciertos y falsas activaciones y verificar el borrado. Comparar distintos niveles de ruido y distancias.
- Probar cinco consultas completas en el modo de voz real. Registrar desde el final de cada frase hasta el primer sonido de respuesta. Cortar la red, confirmar aviso y repetir al recuperarla. Una prueba de eco por sí sola no acredita el diálogo.
- Medir autonomía por separado en la A2. El objetivo de 72 horas sigue pendiente.
