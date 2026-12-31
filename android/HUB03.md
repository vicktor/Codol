# Mi Còdol 0.3 en Android

La pestaña **Empremta** vincula un móvil a tu servidor de Còdol. La placa y el simulador pueden usar el mismo servidor. Cada uno tiene su propio acceso. Los datos del móvil no se copian al ESP32-S3.

## Primera prueba sin placa

1. Configura el [servidor de Còdol](../relay/) para 0.3 con almacenamiento persistente (`CODOL_STATE_DIR`) y una dirección pública HTTPS (`CODOL_PUBLIC_URL`). Mantén la clave de OpenAI o Gemini, el token de Empremta y el de Home Assistant en ese servidor.
2. En la terminal del servidor, ejecuta `python3 relay/fleet03.py pair` desde la raíz del proyecto. Copia el enlace de un solo uso. Con el módulo de Python `qrcode` instalado, añade `--qr invitacion.png` para crear la imagen. Borra la invitación tras vincular el móvil.
3. En **Mi Còdol → Empremta**, elige **Escanear QR** o **Pegar enlace de invitación**. Comprueba la dirección completa antes de vincular. La cámara descodifica en el teléfono y no guarda fotos. La invitación caduca a los tres minutos.
4. Abre **Consultar plan y accesos** para verificar la cuenta. Prueba **Consultar** con «Recuérdame comprar pan en 5 minutos». Confirma y usa **Revisar pendientes** cuando llegue la hora. La orden escrita prueba los comandos del servidor. Para una conversación abierta, usa **Activar IA** en el simulador y acepta el envío de audio al servidor.
5. En el simulador, al aparecer una propuesta, toca **Revisar acción en Empremta** y después **Revisar pendientes**. Las propuestas caducan. Al pulsar **Más tarde** quedan disponibles hasta caducar. **Descartar** las cancela.

El acceso manual admite la URL del servidor y el token del relay de Còdol. El administrador puede generar invitaciones y revocar otros equipos. Cada dispositivo vinculado por QR puede revocar su propio acceso. **Olvidar cuenta** borra el acceso local, los lugares y los avisos periódicos del móvil. Si el móvil se pierde, revoca el acceso desde el servidor. El estado del plan informa de la configuración local del servidor y no procesa pagos.

## Preguntas y acciones

| Prueba | Requisito y resultado |
| --- | --- |
| «¿Qué tengo hoy?» | Marca **Agenda de Empremta** para esta pregunta y habilita la fuente en el servidor. |
| «¿Tengo algún correo importante?» | Marca **Correo de Empremta**. |
| «¿Qué hablamos ayer sobre el proyecto?» | Marca **Buscar en la memoria de Empremta** y activa esa integración en el servidor. |
| «Recuerda que me gusta el azul» | Revisa la nota antes de guardarla en la memoria del servidor. |
| «Enciende la luz del salón» | Configura la luz en Home Assistant con el nombre salón. Revisa la propuesta antes de confirmar. |
| «Sube la persiana del salón» | Requiere una persiana autorizada y confirmación. |
| «Pon el termostato del salón a 21 grados» | Requiere un termostato autorizado. El intervalo permitido es de 18 a 26 °C. |
| «¿Ya ha acabado la lavadora?» | Requiere un sensor configurado en el servidor. La falta de datos no implica fin de ciclo. |
| «Contesta a ese mensaje diciendo que llegaré tarde» | Necesitas un aviso vigente con respuesta directa en Android. Comprueba el destinatario, edita y confirma el envío en Android. |

**Consultar casa y lavadora** muestra las últimas lecturas disponibles. Si el servidor no puede verificar una acción, comprueba el estado antes de repetirla. Los dispositivos de la cuenta comparten datos del hogar y recordatorios. Usa un servidor privado para cada hogar y autoriza solo equipos de confianza.

## Avisos y lugares

- **Revisar pendientes** consulta manualmente las propuestas, la lavadora y los recordatorios. Marcar un aviso como leído lo retira de la cuenta. Consultarlo o recibir la notificación no lo elimina.
- **Activar avisos periódicos** programa una tarea de Android con red disponible y batería suficiente. El intervalo solicitado es de quince minutos. Android puede aplazarla. El servidor devuelve únicamente identificadores y tipos de aviso. La notificación es genérica y se oculta en la pantalla de bloqueo. Reactiva la opción después de reiniciar Android.
- **Avisar a Còdol cuando termine la lavadora** requiere la app abierta y un enlace Bluetooth con OS 0.3 por USB. El teléfono comprueba cada minuto si hay un fin de ciclo de los últimos cinco minutos. El aviso en la placa requiere **Sugerencias de Pelusa**, pantalla de inicio y estar fuera del horario de silencio. Si la placa está ocupada puede omitirlo. En Android sigue pendiente hasta que lo marques como leído.
- En **Lugares**, guarda casa o trabajo estando allí. Concede ubicación precisa y vuelve a elegir el lugar. Activa **Detectar entradas y salidas** y prueba «Recuérdame comprar leche cuando salga del trabajo». El teléfono transmite el nombre lógico del lugar y si estás dentro o fuera. Las coordenadas quedan cifradas en Android. La detección requiere mantener la app abierta y el móvil desbloqueado. Una primera lectura establece la posición. Se descartan muestras imprecisas, antiguas y de transición. Puedes detenerla en **Cancelar ubicación**. Para lugares sin cobertura GPS adecuada, usa recordatorios por hora.

## Aspecto y perfil

En **Descargar catálogo** elige el aspecto y la personalidad por separado. Pelusa, Menta y Mora comparten las animaciones de la mascota. Abre el simulador para ver los cambios locales. Para la placa, conéctala por USB y Bluetooth, revisa las opciones y pulsa **Revisar envío a Còdol**. Después confirma con BOOT en la placa.

Cada envío reemplaza las preferencias anteriores. Activa explícitamente los permisos que quieras conservar. **Preferir mi voz entrenada** es un filtro experimental de la palabra de activación. No autentica al usuario. Las consultas de memoria usan el servidor de voz configurado en la placa. Los permisos de calendario y correo de la placa se gestionan por separado en su perfil.

## Actualización por Wi-Fi

1. Prepara un paquete `.codol` de la Waveshare 1.75C con [firmar.py](../amoled175/firmar.py). La placa debe tener instalada la clave pública del propietario por USB.
2. Conecta el USB y usa una red Wi-Fi de confianza en ambos equipos. Abre el panel de mantenimiento del Còdol. Cierra cualquier sesión previa del navegador.
3. En **Empremta → Actualización por Wi-Fi**, elige el archivo. Android comprueba la estructura, el modelo, la versión y el resumen SHA-256. Comprueba la versión e introduce el PIN de seis cifras de la placa. El acceso a `codol.local` usa HTTP local. El PIN y la sesión de mantenimiento están separados del acceso HTTPS de Empremta.
4. Mantén la alimentación. La placa valida la firma del propietario. Comprueba en pantalla la versión propuesta y pulsa **BOOT** para instalar. Si la transferencia se interrumpe, revisa la pantalla antes de repetir. La transferencia por sí sola no confirma la instalación.

## Verificación

Desde la raíz, ejecuta `bash android/test-hub.sh` con JDK 17 o posterior, Kotlin, org.json y ZXing Core 3.5.4. El script utiliza las dependencias de la caché local de Gradle o las rutas `ORG_JSON_JAR` y `ZXING_JAR`. El mismo conjunto se ejecuta en las pruebas unitarias de Gradle.

Las pruebas sin hardware cubren lectura QR, rechazo de invitaciones no válidas, permisos, tramas de perfil y lavadora, clasificación de ubicación y comprobaciones del paquete OTA. Con un compilador C y Python 3, el script contrasta 97 tramas con el firmware y verifica que la imagen sintética coincide con el formato que acepta `firmar.py`. Para validar el conjunto hacen falta un teléfono, el servidor configurado, la placa y las integraciones reales.
