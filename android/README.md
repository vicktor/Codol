# Mi Còdol para Android

Aplicación nativa en Kotlin para acompañar al [ESP32-S3 de la Waveshare AMOLED 1.75C](../amoled175/). Android proporciona los datos. El firmware calcula y anima la imagen, gestiona los gestos, escucha la palabra de activación y decide cuándo dormir. La versión 0.3 incluye un simulador local para ensayar antes de recibir la placa.

## Prueba sin hardware

1. Abre **Mi Còdol → Abrir simulador**. En el círculo de 466 × 466, desliza hacia arriba para entrar en las aplicaciones. Prueba PWR, BOOT y los gestos. Cambia entre USB y batería. El simulador comparte código C con la placa mediante JNI y usa el audio y los sensores del teléfono.
2. Pulsa **Hablar** y permite el micrófono. Sin un servidor o sin activar la IA escucharás tu voz en modo eco local. En USB activa **Hola Còdol**, espera el tono y haz una pregunta. El entrenamiento es opcional. Prueba diez veces «Hola Còdol» y diez «Còdol» por separado, con frases parecidas y ruido como controles. Usa la puntuación y el motivo del rechazo para evaluar el resultado. El filtro por tono es experimental, no sirve para identificar personas.
3. Prueba las animaciones de Pelusa y sus nueve bocas, los movimientos y **Probar aviso de lavadora**. Las rutinas USB comparten el código de la placa y recuerdan las caricias entre sesiones. El rendimiento de la pantalla y el consumo dependen del teléfono. Para medir autonomía, probar el enlace BLE o instalar una actualización se necesita la placa.
4. Abre **Empremta** y sigue [la guía de conexión, casa y avisos](HUB03.md). En el simulador, **Activar IA** permite conversar con el servidor vinculado durante esa sesión. Espera al tono de escucha. La ventana entre preguntas es de 15 segundos, con un máximo de ocho turnos. Para la agenda, el correo o la memoria de Empremta usa **Consulta privada** y revisa los permisos.

Desactiva el envío de audio para volver al eco local. Las consultas de tiempo real requieren red. Un aviso simulado no ejecuta órdenes domésticas.


[![Tiempo, vinculación y aviso de ejemplo en el firmware](../pruebas/amoled175/Codol-Android.png)](../amoled175/)

## Primera prueba con placa

1. Instala el [firmware de la 1.75C](https://github.com/vicktor/Codol/actions/workflows/amoled175.yml) siguiendo la [guía de la placa](../amoled175/). Elige el paquete normal para empezar. Deja conectado el USB. Pulsa **PWR 1,5 s** y toca la pantalla para probar las siete escenas en modo DEMO. PWR corto cierra la vista.
2. En un teléfono Android 8 o posterior con Bluetooth LE, instala el APK de pruebas. Para obtenerlo desde [GitHub Actions](https://github.com/vicktor/Codol/actions/workflows/android.yml), abre la ejecución correcta y descomprime el artefacto **Mi-Codol-Android-debug**. Las compilaciones de depuración de máquinas distintas pueden llevar firmas diferentes. Utiliza siempre la misma máquina de compilación para conservar la firma entre actualizaciones.
3. En la placa en espera, mantén **PWR 2,5 s** y suelta antes de 4 s. Pulsa **Conectar** en Android. Concede acceso a dispositivos cercanos. En Android 8 a 11, el escaneo BLE puede requerir permiso y servicios de ubicación. La aplicación busca el UUID de Còdol y usa el primer resultado. Si hay varias placas, activa solo la tuya.
4. Si el sistema lo solicita, introduce el PIN que muestra Còdol. Una vez cifrado el enlace, compara el segundo código en las dos pantallas. Pulsa **Coincide** solo si es la placa correcta. Tocar el panel durante el enlace lo cancela. Hay 90 s desde la pulsación para terminar. Si falla con una placa que se ha restablecido, olvida el dispositivo en Android y vuelve a vincularlo.
5. Pulsa **Probar aviso en la placa**. Deberías ver un aviso ficticio durante 10 s. Toca para abrir Avisos. Para desconectar pulsa **Desconectar**, pon la placa boca abajo, mantén PWR 2,5 s o retira el cable USB. No hay reconexión automática.

## Mi Còdol 0.2

Los controles avanzados aparecen con el firmware 0.2 y USB. La app conserva las funciones básicas de la versión 0.1. Si el dispositivo cambia a batería, termina la sesión. Para volver a enlazarlo, alimenta la placa por USB y mantén PWR 2,5 s.

| Pestaña | Qué puedes hacer |
|---|---|
| Inicio | Vincular, sincronizar hora y zona, consultar batería y autorizar por sesión el control de música y «Buscar móvil». El aviso sonoro dura hasta 8 s y respeta el volumen actual. |
| Pelusa | Elegir escritorio, esfera, segunda zona, sensibilidad, brillo, volumen, gestos y activación al levantar. Probar los 21 gestos y las nueve bocas, o encadenar hasta ocho gestos. |
| Agenda | Iniciar el temporizador o Pomodoro, configurar la alarma diaria y preparar una nota, tareas o citas para la placa. |
| Tiempo | Consultar la ciudad y enviar a Còdol el parte actual y hasta tres intervalos de previsión. |
| Avisos | Elegir las aplicaciones, revisar un extracto y preparar una respuesta para una notificación compatible. |
| Sistema | Ver diagnóstico, entrenar la frase, corregir la última detección, activar sugerencias, ajustar la red, abrir mantenimiento y exportar el perfil. |

### Configurar a Pelusa

1. Pulsa **Leer ajustes de Còdol**. El borrador local y los ajustes de la placa son independientes. Selecciona la voz, el estilo y, si quieres, el proveedor. Primero habilita en el [servidor v2](../relay/) las claves y los proveedores admitidos. En la 0.3 el simulador y la pestaña Empremta también pueden conectarse con su propio token.
2. **Conversación continua con USB** permite seguir preguntando cuando aparece «TE ESCUCHO». Hay 15 s para empezar y cada turno nuevo se envía al proveedor configurado. Un toque termina el seguimiento. En batería solo se abre una consulta cada vez.
3. En Empremta, elige qué fuentes quieres autorizar. Hace falta configurar la cuenta en el servidor. Para consultar esos datos se exige USB, enlace activo y confirmación física. Los turnos manos libres no consultan correo ni agenda.
4. Si te interesa que Pelusa anticipe un evento, habilita **Sugerencias de Pelusa** en el perfil y las sugerencias de la sesión en Sistema. La app puede avisar de lluvia al actualizar el parte, de una reunión en los próximos diez minutos de la agenda consultada o de un correo permitido. Configura las horas de silencio. Si coinciden, se desactiva el intervalo.
5. Pulsa **Aplicar y confirmar en la placa** y comprueba la solicitud antes de pulsar BOOT. La operación sustituye el perfil completo. Puedes leerlo de nuevo para verificar el resultado. «Guardar borrador en Android» conserva las preferencias locales y la secuencia de gestos.

### Entrenamiento, agenda y notas

En **Sistema**, prueba primero el detector de serie. Pulsa **Iniciar recuento desde cero** y haz veinte intentos de cada frase en series separadas. Comprueba también qué ocurre al decir palabras parecidas o mantener una conversación normal. Un descarte puede ser ruido. «Sí era mi frase» y «Se activó por error» corrigen únicamente la última muestra disponible durante 15 s. No envían el audio del detector a Android. Para un perfil personal, elige una sola frase, pulsa **Entrenar en la placa**, confirma con BOOT y repítela tres veces después de los tonos.

El permiso de calendario es opcional. Se consultan las próximas 24 horas cuando lo pides y solo se envían los títulos seleccionados tras revisión. La nota, los pendientes y las citas se adaptan a tres líneas de 18 caracteres por categoría. Los cambios de estado de las tareas en la placa duran esa sesión. Al cerrar el enlace se borra el contenido compartido del ESP32. El dictado iniciado en Android solicita reconocimiento local al teléfono, pero el servicio instalado podría usar su propia red.

### Red, actualizaciones y copias

En **Sistema** puedes enviar una red Wi-Fi de 2,4 GHz o restaurar la del instalador. Comprueba la red y confirma en la placa con BOOT. El ESP32 conserva las credenciales sin cifrar en la flash. Los cambios de red reinician el dispositivo. Para configurar el servidor y su token usa el instalador por USB.

Pulsa **Activar mantenimiento en Còdol**, confirma con BOOT y abre **codol.local · OTA firmada** en la misma red. Se cerrará Bluetooth. Desde el navegador puedes descargar el informe JSON con PIN o instalar un archivo firmado por el propietario según la [guía OTA](../amoled175/#panel-web-y-actualizaciones-ota). La instalación requiere otra confirmación física. La copia JSON del perfil es distinta del informe de diagnóstico. Incluye ajustes y secuencia de gestos. Omite las credenciales, el cumpleaños, los permisos personales, las notas y los avisos. Al restaurar se obtiene un borrador local con las sugerencias desactivadas.


## Tiempo

Escribe una ciudad, por ejemplo Barcelona, ES. Pulsa **Consultar el tiempo**, comprueba la localidad y pulsa **Mostrar en Còdol**. La ciudad va a [Open-Meteo](https://open-meteo.com/en/docs/geocoding-api) y las coordenadas del resultado se usan para la [consulta meteorológica](https://open-meteo.com/en/docs). Se guarda la última consulta de ciudad. No se lee el GPS. La fuente es un modelo meteorológico con intervalos de 15 minutos. La lluvia suma lluvia y chubascos en ese intervalo.

El control de actualización periódica sincroniza en silencio los datos de la última ciudad consultada cada 15 minutos mientras la actividad está visible y vinculada. Al salir se desmarca. En la placa, **PWR 1,5 s** recupera el último parte durante 30 minutos desde la recepción. La vista muestra los primeros ocho caracteres de la localidad y la hora local del dato. Sin parte vigente aparece DEMO. Con batería se usa la copia RTC durante 5,5 s por escena sin mantener activo Bluetooth. Ni la frecuencia de imagen ni el objetivo de 72 h se han validado en hardware.

Datos meteorológicos de [Open-Meteo](https://open-meteo.com/) y nombres de lugar de [GeoNames](https://www.geonames.org/). Uso de prototipo. Revisa las [condiciones del servicio](https://open-meteo.com/en/terms) antes de comercializarlo.

## Avisos y respuestas

- Android concede acceso general a las notificaciones. Empieza con una app de prueba en **Elegir aplicaciones**. Autoriza después **Acceso a notificaciones** y vuelve a conectar si al salir se cerró la sesión. La lista empieza vacía. La integración usa los avisos nuevos del usuario actual. No importa el historial ni accede al buzón completo.
- El último aviso compatible queda en memoria hasta dos minutos o hasta que se retire, cambie o descarte. Se filtran categorías privadas, pagos y posibles códigos. Los filtros pueden equivocarse. Para evitar exponer información, deja fuera las aplicaciones sensibles.
- **Mantener avisos al guardar el móvil** inicia un servicio visible de dispositivo conectado, solo para esta sesión. Android 13 y posteriores pedirán permiso para mostrar la notificación de control. Al llegar un aviso permitido, la placa muestra el nombre de la aplicación y «Nuevo aviso». Con el teléfono bloqueado solo se envía «Nuevo aviso». Puedes desconectar desde la notificación persistente. El sistema puede detener el servicio.
- **Revisar para mostrar en Còdol** permite ver exactamente el extracto antes de compartirlo durante 10 s. Se adapta al alfabeto de la pantalla y a cuatro líneas de 18 caracteres de cuerpo. Evita usarlo si alguien puede ver la pantalla. Las conversaciones de voz, confirmaciones, menús y la privacidad de la placa tienen prioridad. Un acuse BLE confirma recepción, no que la pantalla esté libre.
- **Responder desde Android** solo aparece si la aplicación de origen ofrece una acción de respuesta de texto compatible. Se revisan el destinatario, la aplicación, el texto y la vigencia antes de confirmar **Enviar**. La aplicación de origen gestiona la entrega. Nadie puede enviar una respuesta desde la placa o por voz mediante este enlace.
- En un aviso compatible, selecciona «Con dictado» para dar permiso de respuesta a ese aviso concreto. Toca el aviso en Còdol, pulsa «Dictar» y espera al tono. El audio dictado en la placa se procesa en el servidor de voz y su proveedor. El aviso original no se incluye en el dictado. Pulsa «Revisar respuesta dictada en Còdol» en Android antes de decidir si envías el borrador. El teléfono conserva la selección de aplicaciones y la ciudad. El sistema y la placa guardan el vínculo BLE. Los avisos y el contenido de respuesta no se guardan en la memoria persistente de Còdol.

## Compilación y pruebas

Abre este directorio como proyecto de Android Studio, con Android SDK 36, JDK 17, Gradle 8.14.3, NDK 28.2.13676358 y CMake 3.22.1. Mantén las carpetas hermanas amoled175 y firmware al clonar el proyecto. La aplicación usa las vistas y APIs de Android directamente, sin WebView ni dependencias de interfaz. Los módulos de JUnit y JSON para JVM solo se usan para las pruebas.

```sh
gradle :app:testDebugUnitTest :app:assembleDebug
```

La alternativa local `./build-debug.sh` compila sin daemon de Gradle mediante aapt2, kotlinc y D8. Requiere el mismo NDK y CMake, Build Tools 36.0.0, Kotlin 2.2, zip y ZXing core 3.5.4 en la caché de Gradle o en ZXING_JAR. Admite las variables JAVA_HOME, ANDROID_HOME, KOTLINC y KOTLIN_STDLIB (JAR de Kotlin 2.2.21). Guarda el APK y una clave de depuración local en build/. No uses esta clave para publicar. Para las pruebas sin red ejecuta `./test.sh` con org.json 20240303 en caché o su ruta en ORG_JSON_JAR. Desde la raíz del proyecto, `sh amoled175/test.sh` verifica el firmware y `bash pruebas/amoled175/tiempo.sh` genera una captura de 21 s con el código RGB565 y ffmpeg.

Para comprobar el intercambio entre Kotlin y C, ejecuta `bash android/test-wire.sh` desde la raíz. El ensayo usa ASan y UBSan, con 4.480 tramas de Android a la placa y 768 de vuelta. Las pruebas de compatibilidad de tiempo y avisos están en `bash pruebas/amoled175/interop.sh`.

## Protocolo BLE v2

Servicio 615f436f-646f-4c17-9500-426175626572. Característica 615f436f-646f-4c17-9501-426175626572. Se requiere enlace cifrado con autenticación y clave de 16 bytes. Se usa una sola conexión con escrituras confirmadas de hasta 20 bytes. El PIN de emparejamiento y la comparación visual posterior son pasos diferentes.

| Operación | Contenido |
|---|---|
| Lectura | C, versión binaria 2 y seis dígitos ASCII para comparar. Con la versión 1 solo se activan los controles anteriores |
| V | Confirmación del usuario en Android |
| W o w | 20 bytes. Tipo, WMO, día, °C + 100, sensación + 100, humedad, dos enteros sin signo de 16 bits en orden little endian para décimas de mm y km/h, hora, minuto y ciudad ASCII de 8 columnas. W abre la pantalla y w solo actualiza la copia |
| N | Seis escrituras. Tipo N, índice de 0 a 5 y 18 caracteres por bloque. Solo se presenta el conjunto completo en orden y en menos de 5 s |
| X | Descarta el aviso y los fragmentos pendientes |

### Operaciones adicionales de la versión 2

| Operación | Uso después de confirmar el vínculo |
|---|---|
| T | Segundos UTC de 32 bits y desplazamiento local en cuartos de hora |
| P y S | P solicita una lectura del perfil. Escribir S propone un perfil completo que requiere BOOT |
| F | Red en seis fragmentos de 18 bytes. Se confirma en la placa |
| D | Estado de 20 bytes con evento de audio, batería, permisos activos, pantalla, métricas de voz y reposo |
| A | Temporizadores, alarma, entrenamiento, diagnóstico, mantenimiento, galería, restauración de red o corrección de detección |
| B y G | Señal opcional de contexto o secuencia de uno a ocho gestos |
| L | Línea de nota, tareas, agenda o previsión con 18 columnas |
| R | Identificador del aviso con permiso de respuesta. El borrador regresa en cuatro fragmentos de 14 bytes con el mismo identificador |

Los formatos y límites están definidos en [OsWire.kt](app/src/main/java/xyz/bauber/codol/OsWire.kt) y [wire02.h](../amoled175/main/wire02.h). Los enteros multibyte usan orden little endian. Un enlace activo v2 solicita estado cada dos segundos y solo acelera para recoger fragmentos pendientes.

## Validación física pendiente

Probar en un teléfono y una 1.75C reales el primer vínculo, cancelación, pérdida de USB durante el PIN, nueva conexión, avisos con el móvil bloqueado, revocación del permiso, recuperación tras perder la red y reproducción de voz con Wi-Fi y BLE. Medir la corriente de reposo y durante una vista del tiempo, y los tiempos de transferencia del panel. Utilizar avisos ficticios hasta comprobar la privacidad y el destino.


## Pruebas de la 0.3

Desde la raíz, ejecuta `bash android/test-hub.sh` para comprobar los QR, avisos, permisos, compatibilidad del formato OTA y los mensajes BLE. `bash android/test-simulator.sh --voice` ejecuta el simulador nativo y el transporte con un servidor simulado. No conecta con cuentas reales. `bash android/test.sh` cubre ajustes, avisos, meteo y el protocolo anterior.
