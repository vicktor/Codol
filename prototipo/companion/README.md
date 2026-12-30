# Mi Còdol · 0.2.0

Prototipo nativo para iPhone y Mac. El círculo simula la pantalla de 466 × 466 de la Waveshare 1.75C y reutiliza los [gráficos de Pelusa](../../firmware/graficos/pelusa/). No modifica el firmware.

## Probar la app

En el Mac, desde la raíz de este repositorio, ejecuta `./prototipo/companion/Abrir.command`. También puedes abrir el proyecto [MiCodol.xcodeproj](MiCodol.xcodeproj) en Xcode 16 o posterior. El objetivo admite macOS 14 e iOS 17 o posteriores. Para instalar en un iPhone hace falta seleccionar el equipo de desarrollo para la firma. Los destinos de desarrollo están separados de la app [Còdol para Mac](../mac/) que simula la placa y la voz.

| Pestaña | Qué se puede probar | Alcance |
|---|---|---|
| Còdol | Toca a Pelusa, lee un mensaje, pulsa **Responder**, elige una frase o escribe hasta 60 caracteres. Revisa destinatario y texto. | **Simular envío** solo cambia el ejemplo local. No hay envío ni micrófono. |
| Avisos | Abre el correo y avanza a la segunda página. Prueba también una cita, que solo permite cerrar o quitar. | Cuatro ejemplos ficticios. Pulsa **Reiniciar ejemplos** para repetirlos. |
| Tiempo | Elige ciudad, consulta el tiempo local y desplaza horizontalmente la previsión. | Datos meteorológicos de red, independientes de la placa. |
| Filtros | Elige aplicaciones y oculta los nombres y los textos hasta que se toque el círculo. | Solo afecta a la demo. Tocar el círculo no verifica la identidad. |
| Dispositivo | Conecta mediante PIN al panel de mantenimiento, lee la versión y cambia brillo, volumen, gestos y activación al levantar si está disponible. | Cliente del panel actual. Se ha probado la lectura y la escritura con el emulador del Mac. Falta validar la placa física. |

## Tiempo

La consulta inicial se hace al abrir **Tiempo**. Barcelona es el punto de partida. Para consultar otro lugar, pulsa **Cambiar ciudad**, escribe el nombre y selecciona el resultado por región y país. El buscador envía el texto de la búsqueda a Open-Meteo y la consulta de tiempo usa las coordenadas del centro de la localidad. No se piden permisos de ubicación.

La pantalla usa temperatura y sensación térmica en grados Celsius. Los rótulos son orientativos y dependen de la sensación térmica. Por debajo de 5 °C aparece «Mucho frío». Los siguientes tramos comienzan a 5, 12, 18, 25 y 32 °C y muestran «Frío», «Fresco», «Templado», «Calor» y «Mucho calor». No son alertas oficiales. El viento se expresa en km/h y la humedad relativa en porcentaje.

La lluvia en milímetros suma lluvia y chubascos durante el intervalo que indica el proveedor. Cada porcentaje horario indica la probabilidad de precipitación en la hora que termina a esa hora local. Se muestran hasta ocho horas. Los datos son estimaciones meteorológicas del municipio, no lecturas de un sensor de la placa.

La app conserva localmente la última ciudad consultada con éxito y su informe. Al volver a abrirla recupera el informe si se descargó hace menos de un día. Si falla la red o los datos tienen más de 30 minutos, indica «Sin actualizar» junto a la fecha. La actualización automática se hace cada 15 minutos con la pestaña activa y la app en primer plano. **Actualizar** permite repetir la consulta manualmente. El ESP32 no necesita despertarse.

Datos de [Open-Meteo](https://open-meteo.com/en/docs) y topónimos de [GeoNames](https://www.geonames.org/) mediante la [API de localidades](https://open-meteo.com/en/docs/geocoding-api). [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). La app redondea valores, combina los tipos de lluvia, traduce los códigos del cielo y clasifica la sensación térmica. El servicio gratuito de este prototipo es para uso no comercial. Antes de distribuir un producto comercial o incluir suscripciones hay que adaptar el servicio a los [términos del proveedor](https://open-meteo.com/en/terms).

### Cielo animado

En **Tiempo → Ahora**, el círculo sigue la condición del informe de la ciudad y distingue día y noche. La luz, la dirección visual de los elementos, el relieve, el tamaño de las gotas y la fase de la luna son ilustrativos. La velocidad del viento y la precipitación modulan la animación.

- **Lluvia**, **Niebla**, **Sol**, **Nubes**, **Noche**, **Nieve** y **Tormenta** muestran efectos de prueba. Cada escena se puede elegir sin red. La selección no cambia la ciudad ni el pronóstico que aparece debajo.
- **Volver al tiempo real** o **Ahora** restaura el cielo de la ciudad seleccionada. **Pausar** detiene el movimiento. La interfaz respeta la opción del sistema de reducir movimiento.
- El Mac y el iPhone usan Metal cuando está disponible. Se calcula un cielo con nubes volumétricas y después se aplica la refracción de las gotas sobre el cristal. El dibujo de reserva en Canvas simplifica la luz, la lluvia y las nubes. Esta animación pertenece a Mi Còdol y no se ejecuta en el ESP32.

## Enlace al panel

1. **Simulador**. En la app Còdol del Mac pulsa **Panel web**. En Mi Còdol del mismo Mac elige **Dispositivo → Simulador**. Copia la URL completa que comienza por `http://127.0.0.1:` e introduce el PIN que aparece en la pantalla simulada. Esta URL no sirve desde un teléfono.
2. **Placa**. Con el [firmware de la 1.75C con panel](../../amoled175/#panel-web-y-actualizaciones-ota), alimentación USB y Wi-Fi configurada, mantén BOOT tres segundos en reposo y suéltalo. Con el móvil en la misma red de confianza, elige **Dispositivo** y escribe el PIN. El panel utiliza HTTP local sin cifrado en `codol.local`. Evita redes compartidas o no fiables.
3. **Guardar ajustes** envía los cuatro valores y comprueba el resultado con una segunda lectura. **Cerrar sesión** libera el panel. El modo de mantenimiento dura diez minutos y detiene el asistente de voz. No hay sondeo continuo. Si la placa no informa de la batería, se omite el porcentaje. Las actualizaciones firmadas siguen en el panel web.

## Avisos reales pendientes

El prototipo no lee las notificaciones del sistema ni accede a una cuenta de correo. La pantalla circular es una simulación dentro de Mi Còdol. Para que el dispositivo físico muestre avisos y permita responder, hacen falta el transporte Bluetooth del firmware y el permiso del teléfono. El modo de mantenimiento por HTTP queda separado de esos datos.

- En iPhone, [Accessory Notifications](https://developer.apple.com/documentation/accessorynotifications) permite reenviar avisos a un accesorio con extensiones específicas, sujeto a las condiciones de región, cuenta y versión de Apple. [Las respuestas](https://developer.apple.com/documentation/accessorynotifications/responding-to-forwarded-notifications) dependen de las acciones disponibles. La app principal no recibe el contenido de esos avisos para crear una bandeja general.
- En Android se puede plantear un [servicio de notificaciones](https://developer.android.com/reference/android/service/notification/NotificationListenerService) autorizado y usar [respuestas directas](https://developer.android.com/reference/android/app/RemoteInput) cuando la notificación ofrezca esa acción. No se incluye una aplicación Android.
- Para consultar el cuerpo completo de un correo haría falta una conexión autorizada al buzón, por ejemplo a través de [Empremta](../../relay/#consultar-empremta). La previsualización de una notificación puede ser parcial. Un resumen de solo lectura no autoriza el envío.

## Compilación y pruebas

Desde esta carpeta ejecuta los comandos necesarios en un Mac con las herramientas de Xcode.

```sh
./test.sh
./Abrir.command --build
./Abrir.command --ios
```

Las pruebas usan respuestas HTTP locales simuladas, sin credenciales ni red. El segundo comando genera `build/mac/MiCodol.app` con firma local. El tercero crea `build/ios/MiCodol.app` para el simulador de iPhone de la arquitectura del Mac. No instala nada en el móvil.
