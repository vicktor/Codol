# Mi Còdol para Android

Aplicación nativa en Kotlin para acompañar al [ESP32-S3 de la Waveshare AMOLED 1.75C](../amoled175/). Android proporciona los datos. El firmware calcula y anima la imagen, gestiona los gestos, escucha la palabra de activación y decide cuándo dormir. El asistente sigue usando su configuración de voz y el puente existente.

[![Tiempo, vinculación y aviso de ejemplo en el firmware](../pruebas/amoled175/Codol-Android.png)](../amoled175/)

## Primera prueba

1. Instala el [firmware de la 1.75C](https://github.com/vicktor/Codol/actions/workflows/amoled175.yml) siguiendo la [guía de la placa](../amoled175/). Elige el paquete normal para empezar. Deja conectado el USB. Pulsa **PWR 1,5 s** y toca la pantalla para probar las siete escenas en modo DEMO. PWR corto cierra la vista.
2. En un teléfono Android 8 o posterior con Bluetooth LE, instala el APK de pruebas. Para obtenerlo desde [GitHub Actions](https://github.com/vicktor/Codol/actions/workflows/android.yml), abre la ejecución correcta y descomprime el artefacto **Mi-Codol-Android-debug**. Las compilaciones de depuración de máquinas distintas pueden llevar firmas diferentes. Utiliza siempre la misma máquina de compilación para conservar la firma entre actualizaciones.
3. En la placa en espera, mantén **PWR 2,5 s** y suelta antes de 4 s. Pulsa **Conectar** en Android. Concede acceso a dispositivos cercanos. En Android 8 a 11, el escaneo BLE puede requerir permiso y servicios de ubicación. La aplicación busca el UUID de Còdol y usa el primer resultado. Si hay varias placas, activa solo la tuya.
4. Si el sistema lo solicita, introduce el PIN que muestra Còdol. Una vez cifrado el enlace, compara el segundo código en las dos pantallas. Pulsa **Coincide** solo si es la placa correcta. Tocar el panel durante el enlace lo cancela. Hay 90 s desde la pulsación para terminar. Si falla con una placa que se ha restablecido, olvida el dispositivo en Android y vuelve a vincularlo.
5. Pulsa **Probar aviso en la placa**. Deberías ver un aviso ficticio durante 10 s. Toca para cerrarlo. Para desconectar pulsa **Desconectar**, pon la placa boca abajo, mantén PWR 2,5 s o retira el cable USB. No hay reconexión automática.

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
- Los textos de avisos y borradores quedan fuera de Open-Meteo, Empremta y los modelos de voz. El teléfono conserva la selección de aplicaciones y la ciudad. El sistema y la placa guardan el vínculo BLE. Los avisos y el contenido de respuesta no se guardan en la memoria persistente de Còdol.

## Compilación y pruebas

Abre este directorio como proyecto de Android Studio, con Android SDK 36, JDK 17 y Gradle 8.14.3. La aplicación usa las vistas y APIs de Android directamente, sin WebView ni dependencias de interfaz. Los módulos de JUnit y JSON para JVM solo se usan para las pruebas.

```sh
gradle :app:testDebugUnitTest :app:assembleDebug
```

La alternativa local `./build-debug.sh` compila sin daemon de Gradle mediante aapt2, kotlinc y D8. Requiere Build Tools 36.0.0, Kotlin 2.2 y zip. Admite las variables JAVA_HOME, ANDROID_HOME, KOTLINC y KOTLIN_STDLIB (JAR de Kotlin 2.2.21). Guarda el APK y una clave de depuración local en build/. No uses esta clave para publicar. Para las pruebas sin red ejecuta `./test.sh` con org.json 20240303 en caché o su ruta en ORG_JSON_JAR. Desde la raíz del proyecto, `sh amoled175/test.sh` verifica el firmware y `bash pruebas/amoled175/tiempo.sh` genera una captura de 21 s con el código RGB565 y ffmpeg.

## Protocolo BLE v1

Servicio 615f436f-646f-4c17-9500-426175626572. Característica 615f436f-646f-4c17-9501-426175626572. Se requiere enlace cifrado con autenticación y clave de 16 bytes. Se usa una sola conexión con escrituras confirmadas de hasta 20 bytes. El PIN de emparejamiento y la comparación visual posterior son pasos diferentes.

| Operación | Contenido |
|---|---|
| Lectura | C, versión binaria 1 y seis dígitos ASCII para comparar |
| V | Confirmación del usuario en Android |
| W o w | 20 bytes. Tipo, WMO, día, °C + 100, sensación + 100, humedad, dos enteros sin signo de 16 bits en orden little endian para décimas de mm y km/h, hora, minuto y ciudad ASCII de 8 columnas. W abre la pantalla y w solo actualiza la copia |
| N | Seis escrituras. Tipo N, índice de 0 a 5 y 18 caracteres por bloque. Solo se presenta el conjunto completo en orden y en menos de 5 s |
| X | Descarta el aviso y los fragmentos pendientes |

## Validación física pendiente

Probar en un teléfono y una 1.75C reales el primer vínculo, cancelación, pérdida de USB durante el PIN, nueva conexión, avisos con el móvil bloqueado, revocación del permiso, recuperación tras perder la red y reproducción de voz con Wi-Fi y BLE. Medir la corriente de reposo y durante una vista del tiempo, y los tiempos de transferencia del panel. Utilizar avisos ficticios hasta comprobar la privacidad y el destino.
