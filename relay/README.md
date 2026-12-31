# Còdol · Servidor de voz opcional

Para un prototipo privado. Instala juntos `server.py`, `empremta.py`, `assistant03.py`, `state03.py`, `home03.py`, `fleet03.py` y [voices.json](voices.json). El ESP32-S3 detecta la frase de activación en local. Cuando está habilitada la voz por red, envía la consulta al servidor. El servidor llama al proveedor elegido, OpenAI o Gemini, y devuelve audio mono para el altavoz. También puede consultar correo y calendario sincronizados en Empremta si habilitas esa opción. Las consultas son independientes salvo que una 1.75C en modo privado solicite continuidad temporal. El dispositivo debe indicar al usuario cuándo se envía su voz y que la respuesta está generada por IA.

Para probar con el [simulador de Mac](../prototipo/mac/#hablar-con-openai-o-gemini), abre `Con_IA.command` y elige proveedor. La interfaz gráfica usa un canal privado con el proceso auxiliar. En manos libres, tras el saludo, envía cada pregunta automáticamente con hasta tres turnos anteriores. El contexto local se borra tras 15 segundos de silencio o al parar. La opción de Apple Intelligence funciona sin este servidor. El servidor usa Python 3.11 o posterior y su biblioteca estándar, con la zona de sistema `Europe/Madrid` instalada. Solo escucha en `127.0.0.1`. Requiere un proxy HTTPS en la misma máquina para conectar el dispositivo. Este paquete no crea cuentas, no registra dominios ni abre puertos.

## Vinculación y gestión de una casa

Con el entorno de la instancia ya configurado, define `CODOL_PUBLIC_URL` con la base HTTPS de la instancia, sin `/voice`. Usa un nombre de cuenta opcional en `CODOL_ACCOUNT_NAME`. Ejecuta los comandos de administración en la carpeta `relay`, con el mismo usuario y `CODOL_STATE_DIR` que el proceso.

- `python3 fleet03.py pair` crea una invitación privada de un uso que dura 180 segundos. Para mostrar un QR, instala `qrcode[pil]` y usa `python3 fleet03.py pair --qr /ruta/privada/invitacion.png`. El archivo debe ser nuevo. Bórralo después de usarlo. Evita registros de consola compartidos. Cada instalación necesita un código independiente.
- `python3 fleet03.py devices` lista los dispositivos y el plan sin mostrar tokens. `python3 fleet03.py revoke ID` retira el acceso de un dispositivo. Los identificadores de los accesos emitidos son hexadecimales de 32 caracteres. El servidor guarda solo huellas de las credenciales de los clientes.
- `python3 fleet03.py plan Piloto --days 30` habilita los clientes vinculados durante 30 días. `python3 fleet03.py plan Piloto --suspend` suspende los accesos vinculados y anula invitaciones. Para reactivar usa de nuevo el comando sin la opción de suspensión. Sin duración la vigencia es indefinida. El token maestro mantiene el acceso de administración y de voz. Es gestión local de acceso, sin cobros ni facturación.
- Para instalar la placa desde el navegador consulta el [instalador USB](web03/). La [guía Android](../android/HUB03.md) cubre el QR, los permisos, las notificaciones y el envío de actualizaciones OTA firmadas. No publiques los directorios de estado, las invitaciones, la copia de flash ni las claves en tu repositorio.

Las rutas JSON de gestión exigen POST con un cuerpo de hasta 2048 bytes. Usa `{}` para consultar `/v3/account`, `/v3/catalog` o crear una invitación como administrador en `/v3/pair-code`. Canjea el código en `/v3/pair` con `code` y `name`, sin bearer. Con `/v3/device-revoke` envía `id` para revocar tu propio acceso o, como administrador, otro equipo de la casa.

## Còdol OS 0.3 para Android y la 1.75C

El asistente de casa es opcional. Prueba primero en Android, con el ESP32 desconectado y sin sensores configurados. Puedes guardar un recuerdo, recuperarlo y borrarlo, programar un aviso y descartar una propuesta. No hace falta activar micrófono ni datos personales de Empremta para estas pruebas.

1. Usa la configuración de voz del apartado de inicio y revisa [assistant.env.example](assistant.env.example). Introduce las claves mediante el gestor de secretos de tu servidor. Crea una carpeta privada con `mkdir -p -m 700 "$HOME/.local/state/codol"`. Define `CODOL_STATE_DIR` con esa ruta y `CODOL_REQUIRE_V2=1`. Sin carpeta, las rutas de asistente devuelven 404 y la voz conserva el flujo 0.2.
2. Inicia una sola instancia de `python3 -B server.py`. En el proxy HTTPS habilita las rutas necesarias de `/v3/` y conserva las cabeceras `X-Codol-*`. Desactiva en el proxy el registro de peticiones, cuerpos, credenciales y cabeceras de respuesta. Una propuesta puede contener una nota personal. Mantén el servidor de Python en loopback.
3. Vincula cada dispositivo con una credencial distinta. Este prototipo sirve una sola casa y una sola cuenta de Empremta por instancia. Los dispositivos autorizados comparten notas, recordatorios, avisos y los permisos del servidor. Los permisos elegidos en la interfaz restringen la petición, pero cualquier cliente autorizado puede solicitar las fuentes permitidas al servidor. Reserva la vinculación a personas de confianza. Mantén el token maestro fuera de los equipos.
4. Prueba «Recuerda que me gusta el azul» y confirma la propuesta. Prueba «¿Qué recuerdas de mí?» y «Olvida que me gusta el azul». Para los avisos prueba «Recuérdame comprar pan en cinco minutos» o «Recuérdame llamar mañana a las 10:30». Tras la confirmación, revisa los pendientes desde Android. Las horas usan la zona de Madrid. Un cambio de horario que haga ambigua o inexistente una hora requiere otra hora.
5. Con el teléfono y sus permisos de ubicación configurados, prueba «Recuérdame comprar leche cuando salga del trabajo». El teléfono transmite el lugar lógico y si está dentro o fuera. Hace falta observar una transición desde dentro hacia fuera en el mismo teléfono. La primera muestra solo establece el estado inicial. Las coordenadas quedan en el teléfono.

### Empremta y voz

`CODOL_EMPREMTA_TOKEN` y `CODOL_EMPREMTA_SOURCES` habilitan lecturas de agenda y correo con los límites descritos en el apartado de Empremta. Prueba «¿Qué tengo hoy?» o «Lee mi último correo». La búsqueda se limita a registros sincronizados. Sin fecha explícita, el correo cubre hasta siete días y la agenda usa hoy. Una petición de mensajes importantes muestra resultados sin asignarles prioridad. Se pueden buscar palabras con «correos sobre el proyecto». El contenido de una respuesta nunca se interpreta como una orden doméstica.

Para «¿Qué hablamos ayer sobre el proyecto?» habilita además `CODOL_EMPREMTA_MEMORY=1` y el permiso de memoria en esa consulta. Esta lectura usa `recall` en el [MCP de Empremta](https://github.com/vicktor/Empremta/blob/main/src/engine/tools.ts). Solo devuelve hasta dos extractos de mensajes del usuario. La memoria local de Còdol es independiente. Las notas y los recordatorios se guardan en la instancia privada y no se escriben en Empremta.

La voz mantiene el contrato v2 y añade `X-Codol-Assistant: 3` en `/voice`. El proveedor elegido hace una transcripción adicional. El servidor reconoce órdenes de forma determinista en castellano y catalán. Si no reconoce una, continúa la conversación de voz normal con el audio original. Puede aumentar el coste y la latencia. Las consultas de datos personales requieren el modo personal. Las notas de voz persistentes y la búsqueda en la memoria de Empremta requieren también `X-Codol-Memory: 1`. Con `X-Codol-Persona` se elige un estilo del catálogo. El historial temporal está separado por credencial, contexto, proveedor, voz, estilo y modo.

Una propuesta en voz devuelve el PCM habitual y añade `X-Codol-Action`, `X-Codol-Kind`, `X-Codol-Preview` y `X-Codol-End: 1`. La vista previa se convierte a mayúsculas ASCII del alfabeto de la pantalla. Si supera los 108 caracteres o no es representable, se pide reformular la frase. Revisa siempre el texto y el destino antes de confirmar. «Contesta a ese mensaje diciendo que llegaré tarde» en Android prepara un borrador para revisión en el editor de la conversación. El puente carece de una ruta de envío.

### Home Assistant

En el servidor configura `CODOL_HA_URL` y `CODOL_HA_TOKEN` con una cuenta de Home Assistant dedicada y de permisos mínimos. Usa HTTPS. Se admite HTTP local en red de confianza con dirección privada, loopback o nombre `.local`, que expone el token a quien pueda leer el tráfico. El puente usa la [API REST de Home Assistant](https://developers.home-assistant.io/docs/api/rest/) y rechaza redirecciones. Activa solo las entidades necesarias, con un máximo de ocho nombres únicos por grupo. Copia sus identificadores reales desde tu instalación.

| Variable | Prueba | Límite |
|---|---|---|
| `CODOL_HA_LIGHTS` | «Enciende la luz del salón», «Apaga las luces», «Encén el llum del saló» | Solo entidades `light.*`. El plural sin nombre incluye todas las luces autorizadas |
| `CODOL_HA_COVERS` | «Sube la persiana del salón» | Solo [persianas](https://www.home-assistant.io/integrations/cover/) `cover.*` con clase `blind`, `shade` o `shutter`. Excluye accesos y puertas |
| `CODOL_HA_CLIMATES` | «¿Qué temperatura hay en el salón?», «Pon el termostato del salón a 21 grados» | Solo [termostatos](https://www.home-assistant.io/integrations/climate/) `climate.*` configurados en °C y consignas enteras entre 18 y 26 dentro del rango del equipo. No cambia el modo |
| `CODOL_HA_WASHER` | «¿Ya ha acabado la lavadora?» | Una entidad `sensor.*` o `binary_sensor.*` de estado o potencia. Solo lectura |

Las consultas de estado comprueban lo que comunica Home Assistant. Tras una escritura, el puente vuelve a leer el estado. Si indica que no se ha podido verificar el cambio, revisa el dispositivo antes de volver a intentarlo. Una persiana puede seguir en movimiento. No se repiten órdenes automáticamente.

«Avísame cuando termine la lavadora» explica dónde llegará el aviso o qué sensor falta. El seguimiento está activo en cuanto el servidor tiene un sensor configurado. No se crea un segundo aviso ni se estima una hora de fin. Solo el servidor consulta la lavadora cada 30 segundos. Un sensor que informa de `running` y `finished` puede producir un aviso al observar esa transición. Para estados `on`/`off`, el apagado debe durar tres minutos. Con potencia en W o kW hacen falta dos minutos a 10 W o más y luego tres minutos a 3 W o menos. La pausa de un ciclo puede parecer un final. Valida esos umbrales con tu lavadora. Una desconexión o una laguna de más de 75 segundos invalida el seguimiento anterior. La primera lectura de un estado final no produce un aviso. Android recupera las novedades y puede avisar a la placa por BLE. El puente no exige sondeos Wi-Fi del ESP32 en batería. No hay una medición de autonomía de esta versión.

### Contrato del asistente

Las peticiones usan `POST`, `Authorization: Bearer …` y `application/json`. Máximo 4096 bytes por petición. Las respuestas son JSON salvo `/v3/device`. Las fechas numéricas son segundos Unix y los identificadores tienen 32 caracteres hexadecimales minúsculos.

| Ruta | Ejemplo de cuerpo | Respuesta |
|---|---|---|
| `/v3/assistant` | `{"text":"¿Qué tengo hoy?","personal":1,"memory":false}` | `text` y `action`. Sin propuesta, `action` es nulo. Se usa la máscara v2 para `personal`. Por defecto, 0 y memoria desactivada |
| `/v3/home` | `{}` | `lights`, `covers`, `climates`, `washer` y `power` en vatios o nulo |
| `/v3/events` | `{}` | `events` con `id,kind,text,at` y `actions` con `id,kind,preview,expires`. Con `{"personal":0}` se limita a la lavadora y acciones de casa. Con `{"notifications":true}` solo devuelve los identificadores y tipos de avisos, sin acciones ni textos |
| `/v3/confirm` | `{"id":"…","accept":true}` | Resultado en `text`. Usa `false` para descartar |
| `/v3/device` | `{"id":"…","accept":true}` | Confirmación para la placa en `text/plain; charset=us-ascii`. No acepta borradores |
| `/v3/ack` | `{"id":"…"}` | Retira el aviso de todos los dispositivos. Leer no lo retira |
| `/v3/location` | `{"place":"work","inside":true}` | Admite `home` o `work` y un booleano |

Las acciones `light`, `cover`, `climate`, `memory`, `reminder` y `draft` caducan en 120 segundos, desaparecen al reiniciar el proceso y solo se pueden resolver una vez desde la misma credencial. Un intento posterior o una referencia ajena devuelve 410. El servidor conserva en `assistant.sqlite3` las notas, avisos, recordatorios, estado de la lavadora y última presencia por lugar y dispositivo. El contenido de la base se guarda en claro. Protege la carpeta y sus copias. Los avisos vencidos se eliminan al volver a consultar pasados siete días. Los recordatorios vencidos se entregan en la siguiente consulta. La hora de recepción depende de la conexión y de la ejecución que permita Android.

Ejecuta `python3 -B -m unittest -v` desde `relay/`. [test_assistant03.py](test_assistant03.py) usa credenciales y respuestas sintéticas. Cubre ambos proveedores, consultas de Empremta, filtros, expiración, concurrencia, confirmación física, cambios de ubicación y cortes del sensor. Quedan por validar la instalación real de Home Assistant, la cuenta de Empremta, los micrófonos de la placa y los tiempos de red.

## Còdol OS 0.2 en ESP32-S3

Actualiza el servidor y el proxy antes de instalar el firmware. Instala el conjunto de archivos del servidor y configura los secretos por separado. El firmware usa las rutas del mismo servidor y la misma credencial del equipo. No configures claves de OpenAI, Gemini o Empremta en la placa ni en Android.

1. Prueba primero con una sola clave de proveedor y sin datos personales. En un puente dedicado a la 1.75C, define `CODOL_REQUIRE_V2=1` para rechazar dispositivos con el protocolo anterior. Deja el valor inicial 0 para conservar el acceso de la A2 o la BOX. Un equipo antiguo con la misma credencial usa directamente los permisos del servidor.
2. Para permitir que el dispositivo seleccione proveedor, configura ambas claves y define `CODOL_ALLOW_PROVIDER_SWITCH=1`. Con el valor inicial 0 solo se acepta el proveedor principal. Los nombres `CODOL_ALT_MODEL` y `CODOL_ALT_VOICE` permiten sustituir los valores iniciales del segundo proveedor. No hay reenvío automático al otro proveedor si falla una consulta.
3. En USB y sin datos personales, prueba «¿Qué significa una docena?» y continúa con «¿Y dos?». El identificador de conversación se genera en la placa. Los tres turnos anteriores pueden incluir audio y respuestas en memoria del puente y se reenvían al mismo proveedor. El puente conserva hasta ocho conversaciones y descarta cada una tras un máximo de 60 s de inactividad. Ese margen cubre reproducción, escucha, grabación de la frase siguiente y reconexión. Cambiar de proveedor, voz o estilo inicia un historial separado. Una despedida reconocida en la respuesta borra el hilo. Al cancelar, el dispositivo descarta el identificador localmente y la copia del puente caduca sin otro envío.
4. Si necesitas datos personales, habilita la integración como se explica más abajo. `CODOL_EMPREMTA_SOURCES=calendar` limita el servidor a la agenda. Usa `email` para el correo o `calendar,email` para ambas fuentes. Hace falta también la selección en la placa. El puente rechaza permisos superiores a los habilitados. La consulta de cabeceras a Empremta puede devolver elementos mixtos. El puente filtra localmente y excluye las fuentes deshabilitadas antes de consultar el detalle o sintetizar la respuesta. Los recuentos de las categorías ocultas se codifican a cero. Ni el dictado ni las consultas personales reciben historial.
5. Para preparar una nota o un borrador, permite `POST /dictate` en el proxy. Solo se solicita texto al proveedor. La salida se adapta al alfabeto de la pantalla y pierde los acentos. Un texto vacío, ilegible o superior a 192 bytes produce error. Revisa cada resultado. Nunca se envía un mensaje ni se escribe en la agenda desde esta ruta.

La salida progresiva comienza después de recibir y validar el WAV completo del proveedor. El puente escribe PCM en bloques de hasta 6.400 bytes y la placa puede reproducirlos mientras descarga el resto. Esto reduce la espera de transferencia. La generación del proveedor sigue siendo una operación completa. Para conservar energía en batería, deja el callback de reproducción desactivado, recibe el audio, detén la radio y comienza la reproducción. El transporte verifica cancelación durante asociación, sincronización, espera de cabeceras y transferencia. Algunas fases como la conexión TLS bloquean hasta su plazo. Una cancelación no deshace solicitudes ya enviadas ni garantiza evitar el coste.

### Contrato v2

La placa envía `Content-Type: application/vnd.codol.pcm-v2` y `X-Codol-OS: 2` en todas las rutas. El servidor devuelve `X-Codol-OS: 2` en cada respuesta 200. Un servidor antiguo rechazará el nuevo tipo MIME, lo que evita que ignore silenciosamente las restricciones del equipo. La aplicación conserva la URL que termina en `/voice` y sustituye ese último componente para el resumen y el dictado.

| Cabecera | Valores |
|---|---|
| `X-Codol-Options` | Cuatro enteros separados por comas. Por ejemplo, `1,5,2,0` solicita OpenAI, coral, tono cálido y modo privado |
| Primer entero | 0 usa el proveedor del servidor, 1 OpenAI y 2 Gemini |
| Segundo entero | 0 conserva la voz elegida en el servidor. Con proveedor explícito se admite el índice desde 1 del [catálogo](voices.json) |
| Tercer entero | 0 conserva el estilo del servidor, 1 conciso, 2 cálido y 3 humor suave |
| Cuarto entero | 0 privado, 1 agenda, 2 correo y 3 ambas fuentes. El dictado exige 0 y el resumen exige un permiso de lectura |
| `X-Codol-Context` | Opcional solo en `/voice` privado. Son 32 caracteres hexadecimales minúsculos. Evita registrarlo en el proxy |
| `X-Codol-End` | El servidor devuelve 1 al reconocer una despedida breve en la respuesta. Es una heurística |

La cabecera de modo selecciona preferencias. La autorización efectiva depende de los secretos configurados en el servidor. Utiliza un proceso y token dedicados por equipo, especialmente si das acceso a datos personales. Usa un único proceso por token para mantener el contexto en memoria. Una activación por voz no identifica al hablante.

El firmware expone la fase, el último código HTTP y el tiempo hasta el primer bloque. `WIFI` indica asociación, `CLOCK` sincronización, `HTTPS` conexión y envío, `RELAY` espera de respuesta, `PLAY` reproducción, `CANCEL` cancelación y `DONE` recepción satisfactoria. Un 415 indica que debes revisar la versión del puente o la configuración del proxy.

Las pruebas [test_os02.py](test_os02.py) recorren el protocolo con respuestas sintéticas. [test_transport.py](test_transport.py) compila el cliente C real contra un transporte simulado para comprobar entrega progresiva, cancelación, apagado de Wi-Fi, dictado, respuesta de agenda y compatibilidad anterior. Queda por medir el tiempo al primer sonido en la placa física con un proveedor real.

## Comprobar sin credenciales ni red

Desde este directorio, ejecutar el siguiente comando.

```sh
python3 -B -m unittest -v
```

Las pruebas en [test_server.py](test_server.py), [test_voice.py](test_voice.py), [test_summary.py](test_summary.py) y [test_empremta.py](test_empremta.py) usan voces y registros sintéticos, bloquean conexiones y DNS y simulan las respuestas HTTPS. Cubren el recorrido por los dos proveedores, la separación de credenciales, los límites del audio, el resumen del día y el acceso de solo lectura. Con `cc` instalado también prueban el lector de la cabecera de resumen del firmware. Quedan por validar el servicio desplegado, las cuentas reales, la latencia y la reproducción en placa.

## Arranque local

1. Crear un token aleatorio exclusivo para este equipo con `python3 -c 'import secrets; print(secrets.token_urlsafe(32))'`. Guardarlo de forma privada. Es el valor común de `CODOL_TOKEN` en el servidor y `CODOL_RELAY_TOKEN` en la configuración local del firmware.
2. Obtener una clave de un proyecto de API con acceso al modelo y límites de gasto adecuados. Reservarla exclusivamente para el servidor. No incluirla en el firmware, el repositorio ni los archivos de entrega.
3. Desde este directorio, en una terminal Bash o Zsh, cargar los secretos sin escribirlos en el historial y arrancar en primer plano.

```sh
export CODOL_TOKEN="$(python3 -c 'from getpass import getpass; print(getpass("Token propio de Còdol > "))')"
export CODOL_PROVIDER=openai
export OPENAI_API_KEY="$(python3 -c 'from getpass import getpass; print(getpass("Clave del proveedor > "))')"
python3 -B server.py
```

Para usar Gemini cambia las dos líneas del proveedor por las siguientes antes de arrancar. Deja `CODOL_MODEL` sin definir para usar el modelo predeterminado del proveedor.

```sh
export CODOL_PROVIDER=gemini
export GEMINI_API_KEY="$(python3 -c 'from getpass import getpass; print(getpass("Clave de Gemini > "))')"
```

El mensaje de arranque indica la dirección de bucle local. Con Ctrl+C se detiene el servicio. Al terminar, retirar las variables de la terminal con `unset CODOL_TOKEN OPENAI_API_KEY GEMINI_API_KEY CODOL_EMPREMTA_TOKEN`. Para uso continuado, inyectar los secretos desde el gestor del servicio bajo una cuenta dedicada. Rotar el token del dispositivo si se comparte un binario o un archivo de configuración que lo contenga.

| Variable | Valor inicial | Límites |
|---|---|---|
| `CODOL_TOKEN` | Obligatorio | 32–128 caracteres ASCII, letras, cifras, punto, guion, guion bajo o virgulilla |
| `CODOL_PROVIDER` | `openai` | `openai` o `gemini` |
| `OPENAI_API_KEY` o `GEMINI_API_KEY` | Obligatoria para el proveedor elegido | Distinta del token del equipo |
| `CODOL_VOICE` | `alloy` o `Kore` | Nombre exacto del [catálogo](voices.json) del proveedor |
| `CODOL_PERSONALITY` | Pelusa | Estilo de conversación de hasta 900 bytes UTF-8, sin credenciales |
| `CODOL_MODEL` | `gpt-audio-1.5` o `gemini-3.8-flash` | Modelo compatible con entrada de audio y llamadas a funciones |
| `CODOL_TTS_MODEL` | `gemini-3.8-flash-tts` | Solo Gemini, síntesis en WAV |
| `CODOL_EMPREMTA_TOKEN` | Desactivado | Token personal `emps_…`, exclusivo de la cuenta del propietario |
| `CODOL_EMPREMTA_URL` | `https://empremta.bauber.xyz/mcp` | Único origen admitido |
| `CODOL_PORT` | 8787 | 1–65535, solo en 127.0.0.1 |
| `CODOL_TIMEOUT` | 20 s | 2–60 s compartidos entre las llamadas externas de cada consulta |
| `CODOL_CONCURRENCY` | 2 | 1–8 conexiones locales simultáneas |
| `CODOL_RPM` | 12 | 1–120 consultas autenticadas por ventana móvil de 60 s |
| `CODOL_MAX_TOKENS` | 512 | 64–1024 tokens como máximo en la respuesta del modelo |

OpenAI recibe WAV con [Chat Completions](https://developers.openai.com/api/docs/guides/audio-chat-completions) y devuelve voz directamente. Gemini recibe [audio en Interactions](https://ai.google.dev/gemini-api/docs/audio) y su respuesta breve pasa a [síntesis](https://ai.google.dev/gemini-api/docs/speech-generation). Elige un proyecto con los modelos habilitados y límites de coste. No hay reintentos ni cambio automático de proveedor. Se hace una llamada de generación con OpenAI o dos con Gemini, más una si hay que resumir resultados. El límite de consultas se aplica por proceso y se restablece al reiniciar. Mantén el plazo total por debajo de los 30 s del dispositivo. La resolución DNS y el transporte pueden añadir latencia.

### Elegir voz y personalidad para la placa

El ESP32 utiliza la voz que genera el servidor. Para cambiar el perfil, configura el proceso del servidor antes de arrancarlo o reinícialo con los ajustes nuevos. Por ejemplo, para OpenAI puedes usar lo siguiente.

```sh
export CODOL_PROVIDER=openai
export CODOL_VOICE=coral
export CODOL_PERSONALITY='Habla de tú, con calma y humor suave. Ofrece un paso concreto cuando haya un problema.'
```

Para Gemini, usa `CODOL_PROVIDER=gemini` y una voz de su catálogo como `Sulafat`. Elige un modelo y una cuenta que admitan la voz. La misma voz lee el saludo del Mac y el resumen del día. El proveedor recibe el estilo como preferencia de tono de las preguntas de conversación. Los textos fijos de prueba y resumen quedan fuera de ese ajuste. Evita incluir datos privados. El simulador gráfico mantiene sus propios ajustes por proveedor y no cambia la configuración de un servidor externo.

## Consultar Empremta

1. Comprueba en tu cuenta de Empremta que están sincronizadas las fuentes que quieras consultar y que la zona horaria del perfil coincide con Madrid. El servicio solo ve la información sincronizada y permitida por tu cuenta. Por ejemplo, puede faltar una repetición de una cita, un correo reciente o un mensaje excluido por el conector.
2. En Mac, marca Empremta en `Con_IA.command` y elige **Modo manual**. Para el servidor independiente carga antes de iniciarlo la variable siguiente con un token personal de Empremta. No utilices claves de administración ni de producto.

```sh
export CODOL_EMPREMTA_TOKEN="$(python3 -c 'from getpass import getpass; print(getpass("Token personal de Empremta > "))')"
```

3. Prueba «¿Qué reuniones tengo mañana?» o «¿Hay correo de Ana de ayer?». Se admite una fuente por pregunta, de uno a siete días naturales, con un filtro de hasta 80 caracteres. Las horas usan la zona local del perfil. Para desactivar la integración reinicia el proceso sin la variable o abre otra sesión en el Mac sin Empremta.

En el flujo de voz v2 el modelo puede pedir una búsqueda. El servidor valida los argumentos y solo admite `review_period` y `read_item` en el MCP de Empremta. El listado que llega al servidor puede contener otras fuentes. Se filtra por tipo, fecha y estado antes de leer detalles. Como máximo se consultan tres páginas y seis detalles. El proveedor puede recibir hasta cuatro resultados con título, autor, hora y un extracto de hasta 180 caracteres por resultado. Una respuesta parcial se marca como tal. Un error de acceso no equivale a una agenda vacía. La voz generada puede equivocarse. Comprueba la fuente si la decisión es importante.

**Uso privado.** Cada proceso del servidor corresponde a una sola cuenta. Un dispositivo con el token del puente puede pedir los datos de esa cuenta. Còdol no verifica la identidad de quien habla. En la placa, una activación accidental puede iniciar una pregunta. En la app del Mac, Empremta requiere el modo manual y confirmación de cada envío. Los extractos se tratan como datos y nunca habilitan una segunda búsqueda o cambios en la cuenta. Aun filtrados, pueden contener datos sensibles. Nunca introduzcas el token personal en la placa ni en el panel. Para retirar el acceso de un dispositivo, cambia el token del puente y reinicia el servidor. No compartas la misma instancia entre clientes.

### Resumen del día con doble pulsación en BOOT

Para oír el resumen, habilita Empremta en el servidor y deja pasar la ruta `/summary` en el proxy. Còdol mantiene el mismo token de dispositivo y sustituye el final `/voice` de la URL por `/summary`. Esta acción no envía grabaciones ni requiere la frase de activación. La respuesta se oye en voz alta. Usa el botón en un lugar privado.

El servidor hace una sola consulta de lectura `review_period` para el día de Madrid. Cuenta las citas que empiezan en el minuto actual o después y los correos de hoy recibidos hasta ese minuto. Indica la hora de la siguiente cita y la del correo más reciente que aparecen en la consulta. El recuento incluye mensajes leídos. No solicita los cuerpos de los mensajes ni envía nombres, asuntos o direcciones al proveedor. Genera localmente una frase breve en español y solicita una sola síntesis al proveedor elegido. No hay consultas periódicas.

El resultado refleja lo sincronizado en Empremta. Si no caben todos los elementos en una página, la locución avisa de que el resumen es parcial y las horas solo describen lo visible en esa página. Ante un fallo de lectura del servicio se devuelve un error. No se anuncia una agenda libre.

## Enlace TLS con el ESP32-S3

El módulo [http.server](https://docs.python.org/3/library/http.server.html) sirve para este prototipo local. No exponerlo directamente a Internet. Para probar dentro de una red de confianza, usar un nombre de servidor que el dispositivo resuelva y un certificado cuya cadena valide su almacén de confianza. Mantener la comprobación de nombre, fecha y autoridad en el microcontrolador. El dispositivo necesita sincronizar la hora antes de llamar.

Ejemplo orientativo para un administrador que ya dispone de [Caddy con HTTPS](https://caddyserver.com/docs/automatic-https). Sustituir el dominio de ejemplo por el nombre autorizado. Mantener restringido el acceso al proxy a las redes previstas, sin registrar cuerpos, cabeceras de autorización ni transcripciones. El ejemplo no se ha desplegado. Consultar las directivas [request_body](https://caddyserver.com/docs/caddyfile/directives/request_body) y [reverse_proxy](https://caddyserver.com/docs/caddyfile/directives/reverse_proxy) según la versión instalada.

```caddyfile
voz.example.org {
    @voice {
        method POST
        path /voice /summary /dictate
    }
    handle @voice {
        request_body {
            max_size 256000
        }
        reverse_proxy 127.0.0.1:8787 {
            transport http {
                dial_timeout 2s
                response_header_timeout 25s
            }
        }
    }
    handle {
        respond 404
    }
}
```

El proxy debe preservar `Authorization`, el cuerpo binario, el tipo MIME, una longitud explícita en ambos sentidos y las cabeceras de respuesta opcionales `X-Codol-Day` y `X-Codol-Gesture`. Si usas un prefijo de ruta, retíralo en el proxy para las tres rutas. Evitar redirecciones, compresión, transferencia por fragmentos, reintentos de POST y almacenamiento temporal en disco. En el firmware configurar `CODOL_RELAY_URL` con la URL completa, por ejemplo `https://voz.example.org/voice`, y el token propio del dispositivo. Nunca usar `localhost` como destino del ESP32. La compilación de red es opcional y debe respetar los controles eléctricos de la placa.

## Formatos comunes y compatibilidad

| Campo | Requisito |
|---|---|
| Método y ruta | `POST /voice`, `POST /summary` o `POST /dictate` (solo v2), sin parámetros y con la misma cuota |
| Autenticación | `Authorization: Bearer <CODOL_TOKEN>` |
| Contenido | El tipo MIME de v2 o `Content-Type: application/octet-stream` en clientes antiguos (opcional en el resumen antiguo) y una cabecera `Content-Length` explícita |
| Entrada de voz | PCM con signo de 16 bits little-endian, mono a 16 kHz, sin cabecera WAV. Entre 8000 y 256000 bytes pares, 0,25–8 s |
| Entrada del resumen | Cuerpo vacío y `Content-Length: 0` |
| Salida correcta | HTTP 200 de tipo `application/octet-stream`, PCM con longitud par explícita y hasta 640000 bytes, 20 s. El dictado devuelve `text/plain; charset=us-ascii` de 1 a 192 bytes |
| Fallos | Cuerpo vacío. 400 por formato, 401 por token, 403 por modo personal desactivado al pedir resumen, 404 por ruta, 405 por método, 408 por espera de lectura, 409 por una consulta simultánea con el mismo identificador, 411 por falta de longitud, 413 por exceso, 415 por MIME, 417 por `Expect`, 422 por dictado no representable, 429 por cuota, 502 por respuesta externa inválida, 503 por saturación y 504 por espera del proveedor |

En `/voice`, `X-Codol-Gesture` sugiere un único gesto al terminar el audio. Admite `hug`, `celebrate`, `birthday`, `doubt`, `mail`, `calendar` y `question`. El canal privado de la app utiliza el campo opcional `gesture`. Se compara la transcripción de salida de OpenAI o el texto previo a la síntesis Gemini con la tabla de [voices.json](voices.json). Gana la primera expresión que coincide por palabras completas, ignorando mayúsculas y tildes. Una interrogación final sirve como última pista. Si no hay texto o coincidencia se omite la indicación. Nunca contiene texto libre, no inicia acciones y no requiere una petición adicional. Evita registrar las cabeceras de contexto en el proxy.

El campo `character` define la identidad de Pelusa en las consultas de conversación. El texto editable `personality` se aplica como preferencia de tono. Las escenas son ejemplos de la interfaz y quedan fuera de la conversación, el saludo y el resumen.

Solo el resumen correcto devuelve `X-Codol-Day`. Por ejemplo, `02,05,1430,0` indica dos citas pendientes, cinco correos, primera cita a las 14:30 y lista completa. Cada recuento va de `00` a `20`. Sin citas, la hora es `----`. El último campo es `1` si la lista es parcial. El dispositivo puede reproducir el audio aunque falte la cabecera o no sea válida. Evita registrar esta cabecera en el proxy.

[server.py](server.py) pide respuestas de hasta 25 palabras en el idioma de la consulta. Convierte el WAV PCM de 16 bits a 16 kHz mediante un filtro de paso bajo y remuestreo polifásico. Si hay dos canales, promedia ambos. Una respuesta truncada, sin audio o de más de 20 segundos produce error.

**Privacidad.** El servidor procesa el audio en memoria y evita escribir grabaciones y registros de peticiones. El modo 0.3 guarda los textos de notas y recordatorios aprobados, incluidos los que se hayan dictado. Solo el proveedor elegido recibe el audio. Si hay búsqueda, el turno enviado para resumir los resultados incluye la pregunta original. Gemini recibe únicamente el texto de la respuesta en la fase de síntesis. Las peticiones de generación usan `store=false`. Esto no garantiza retención cero por parte de los servicios externos. Consulta las condiciones de [OpenAI](https://developers.openai.com/api/docs/guides/your-data) o [Google](https://ai.google.dev/gemini-api/terms) antes de usar datos personales.
