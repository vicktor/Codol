# Còdol en el Mac

Conoce a Pelusa v2, la mascota de Còdol. Prueba la activación sin una placa con el detector local o entrena tus propias tomas. La app empieza con el micrófono apagado. Funciona en local sin cuenta ni conexión.

## Abrir

Si recibiste **Codol.app**, ábrela con doble clic. Si tienes el código fuente, conserva las carpetas `firmware`, `relay` y `amoled175` al lado de `prototipo` y abre **Abrir.command**. También puedes ejecutar desde la raíz del proyecto lo siguiente.

```sh
./prototipo/mac/Abrir.command
```

Para compilar hacen falta macOS 13 o posterior y las herramientas de línea de comandos de Xcode con Swift. Si faltan, se instalan con `xcode-select --install`. El script compila para la arquitectura del Mac y deja una app con firma local en `prototipo/mac/build/1.7.1/Codol.app`. No requiere paquetes adicionales. Una copia compilada en Apple Silicon necesita un Mac compatible. La firma local carece de notarización de Apple.

## Probar PWR y BOOT

Los botones laterales quedan a la derecha del círculo. Haz clic, doble clic o mantén pulsado y suelta cuando el indicador muestre **Suelta**. Si prefieres un único clic, abre **Botones ▾** junto al título y elige una pulsación. El menú reproduce los tiempos de los botones con el [mismo código que la placa](../../amoled175/main/buttons175.h). La primera pulsación corta espera 350 ms para distinguirla de una doble.

| Pulsación | Resultado |
|---|---|
| PWR | Despierta a Pelusa o enciende Còdol si lo apagaste. |
| PWR dos veces | Silencia el micrófono o permite volver a usarlo. El silencio se guarda en las preferencias de la app y sigue activo al girar el dispositivo boca arriba. Reactivarlo no inicia una grabación. |
| PWR durante 4 s | Apaga el simulador, detiene el audio y el panel web y descarta la grabación. Pulsa PWR para encenderlo sin cerrar la ventana. |
| BOOT | Detiene el modo manos libres. Fuera de ese modo, graba hasta 8 s. Si hay una sesión manual con proveedor de red, pide confirmar el envío. Sin IA, deja una grabación local. |
| BOOT dos veces | Muestra un ejemplo local. Si activaste Empremta en **Con_IA.command**, pide permiso para consultar y escuchar el resumen de hoy. |
| BOOT entre 1,2 y 3 s | En la pantalla principal avanza un gesto o una boca de la galería. |
| BOOT durante 3 s o más | Abre el panel web en modo USB. |
| BOOT con confirmación pendiente | Deja BOOT libre durante 250 ms y haz un solo clic corto. El micrófono sigue cerrado. Una pulsación anterior, doble o de 1,2 s o más no confirma. |

Para probar sin usar la voz, abre **Simular movimientos** y elige **Batería**. Pulsa PWR para despertar la pantalla. Verás «75 % · Batería simulada» durante la vista previa. Es un valor de prueba independiente de la carga del Mac. Pulsa BOOT para simular la escucha. Haz doble clic en PWR para silenciar el micro. Haz doble clic en BOOT para ver el resumen de ejemplo durante seis segundos sin quitar el silencio. Gira boca abajo y comprueba que BOOT doble tampoco muestra datos. Al volver boca arriba, el micrófono sigue silenciado. Haz doble clic en PWR para reactivarlo. Con la batería simulada, BOOT largo explica que el panel necesita USB. La escucha y el resumen de esta vista son siempre ficticios.

Abre **Botones ▾** y elige **Ensayar confirmación de correo…** o **Ensayar confirmación de cita…**. Pulsa BOOT para aceptar o PWR para cancelar. También puedes cancelar tocando la pantalla o esperando 15 s. Son pruebas locales sin conexión. No se envía ningún mensaje ni se modifica el calendario. En cambio, al pulsar **Borrar** junto al detector, BOOT sí confirma el borrado local del historial o perfil seleccionado.

El resumen real usa `POST /summary` con el token del puente y cuerpo vacío. No graba audio. Consulta los datos sincronizados de hoy y entrega al proveedor de voz cantidades y horas, sin asuntos, autores ni contenido de mensajes. Muestra los recuentos en pantalla durante la reproducción si el servidor incluye la cabecera de resumen. La indicación «parcial» significa que podrían faltar elementos. Un error de conexión no se sustituye por datos ficticios.

## Panel web y actualizaciones de prueba

1. Desde la pantalla principal de Còdol 1.7.1 pulsa **Panel web** y luego **Abrir en navegador**. Introduce el PIN de seis cifras de la ventana del simulador. El servidor escucha en una dirección `127.0.0.1` con puerto temporal. Así puedes probar a la vez una placa real en `codol.local` sin conflictos de nombre.
2. Cambia brillo, volumen, despertar al levantar o gestos y guarda los ajustes. Comprueba en la app que coinciden. El volumen del sistema no cambia. El brillo y los gestos se reflejan en la simulación. El silencio boca abajo sigue funcionando.
3. Pulsa **Probar actualización** en la web. El Mac genera y firma una imagen de prueba. Puedes cancelar desde la web mientras está pendiente. Para instalarla en el simulador, vuelve a la ventana de Còdol y haz un solo clic corto en el botón lateral **BOOT** cuando aparezca **Pulsa BOOT para instalar**. Tras la simulación del arranque debe subir el número de versión.
4. Prueba otra vez y pulsa **Simular fallo**. Comprueba que se recupera el número de versión anterior. Prueba también **Desconectar USB** durante el proceso. Cierra la pestaña antigua y abre de nuevo el panel desde la app después de reconectar.
5. Al pulsar **Volver al simulador**, desconectar USB o agotarse los diez minutos se cierra el servidor. Un nuevo enlace genera otra dirección y otro PIN. Los ajustes y versiones de prueba duran mientras la app sigue abierta.

El simulador utiliza el [mismo HTML](../../amoled175/web/index.html) que el ESP32 y una clave efímera independiente. Solo procesa su propia imagen ficticia y nunca la ejecuta. No modifica la placa, no abre el micrófono y no necesita cuenta de IA. La prueba por navegador comprueba el flujo de uso. La [instalación real](../../amoled175/#panel-web-y-actualizaciones-ota) requiere probar la radio, la memoria flash y la recuperación del cargador en la placa.

Para comprobar el protocolo en macOS, usa `./Abrir.command --test` y `./Abrir.command --test-panel` en la carpeta de la app. La segunda prueba necesita permiso para escuchar conexiones locales.

## Probar los movimientos de Pelusa

Pulsa **Simular movimientos** en la ventana principal. El micrófono real queda apagado en este panel, incluso cuando pone «Escucha simulada». No hace falta mover el Mac ni tener placa. Los botones generan muestras de aceleración en tres ejes y pasan por el [mismo detector en C](../../amoled175/main/motion175.c) que en la 1.75C. El círculo y los valores X, Y, Z muestran la inclinación y la aceleración en milésimas de g.

1. Elige **Batería**. La pantalla se queda negra. Pulsa **Levantar** y espera a que acabe de inclinarse. Aparece Pelusa durante 8 segundos. **Dejar en mesa** vuelve a apagarla.
2. Prueba **Tocar pantalla** desde el reposo. También puedes pulsar **Doble golpe** con Pelusa visible. Verás la escucha simulada. Otro toque cancela el turno.
3. Elige **USB**. Arrastra dentro de la pantalla circular para inclinar a Pelusa o usa **Izquierda** y **Derecha**. Un clic sin arrastrar equivale a tocar. **Agitar** la enfada durante dos segundos.
4. Prueba **Boca abajo** mientras escucha. Se cancela la escucha, se bloquea el toque y Pelusa se duerme. **Boca arriba** devuelve el modo USB tras estabilizarse. En batería se apaga la pantalla.
5. Pulsa **Volver al simulador** o Escape para recuperar las pruebas de voz, animaciones e historial.

Cada botón reproduce un gesto completo desde su postura inicial. El panel prueba el reconocimiento y las reacciones. La latencia de arranque, las interrupciones eléctricas, la protección ante movimientos repetidos en reposo y el gasto de batería se comprueban en la placa.

## Probar la AMOLED 1.75C

La 1.7.1 arranca con **AMOLED 1.75C · ESP32-S3** seleccionado. Usa el [clasificador de la placa](../../amoled175/main/wake175.c), los mismos pesos y un umbral de 0,95. No necesita Whisper, entrenamiento ni una cuenta de IA. Es la escucha de fábrica en USB. El micrófono, la acústica y la conversión de entrada del Mac pueden cambiar los resultados.

1. Pulsa **Probar frase**, espera a que se encienda el indicador del micrófono y di «Hola, Còdol» o «Còdol». Haz una pausa. El detector procesa segmentos de hasta 2 segundos.
2. Para una serie de intentos elige **Probar un minuto**. Alterna las dos frases, deja un segundo entre ellas y prueba palabras parecidas como «Codo» y «Todo». Puedes parar antes del minuto. Este modo cuenta detecciones locales sin iniciar una conversación.
3. En **Historial**, marca qué dijiste en los últimos 12 intentos y pulsa **Aplicar**. El contador de activaciones incluye las falsas. Los aciertos se calculan sobre los intentos marcados. También puedes marcar un único intento con **Indicar qué dije…**. Las etiquetas sirven para medir el detector y no modifican sus pesos ni su umbral.
4. Si el historial muestra un guion, el modelo no devolvió una puntuación para las frases de activación. «Por debajo del umbral» indica una candidata con una puntuación inferior a 0,95. Las pruebas sin voz detectable no se cuentan como intentos puntuados.
5. Con **Probar nota de voz…** puedes probar hasta doce frases en un WAV o M4A local y repetir el mismo archivo en IA Mac. Los historiales son independientes. **Borrar** borra solo los resultados del detector seleccionado. La app descarta los resultados al salir.

Para verificar la equivalencia con el firmware se pueden generar los [480 clips de examen](../../pruebas/amoled175/) y ejecutar desde la raíz `prototipo/mac/build/1.7.1/Codol.app/Contents/MacOS/Codol --verify-175 /tmp/codol/test`. La prueba verifica la segmentación y las dos matrices de resultados de referencia.

## IA Mac

Si has incluido el codificador, elige **IA Mac · Whisper** en el menú de detectores. Pulsa **Probar frase** y di «Còdol» o «Hola, Còdol» una vez. No necesitas grabar ejemplos previos. Con **Probar un minuto** puedes alternar las dos frases durante un minuto, con una pausa entre intentos. Prueba también otras palabras. El contador mide activaciones, incluidas las falsas. No conoce tu intención.

**Probar nota de voz…** analiza un archivo del Mac sin activar el micrófono. Prueba un WAV o M4A de hasta un minuto, mono o estéreo, con un máximo de doce frases de 0,3 a 2 segundos. Deja un segundo de silencio entre ellas. Una serie útil es «Còdol», «Hola Còdol», «Codo» y «Hola Còdol». Deberían aparecer cuatro resultados y el tercero debería ser **Otra**. Si macOS no puede configurar la conversión de un M4A, la app intenta usar FFmpeg local si está instalado. También puedes exportar la nota en WAV.

**Historial** permite corregir las doce últimas pruebas evaluadas. Si usas la escucha continua, detenla primero. En **Lo que dije** selecciona la frase correcta o **Otra** y pulsa **Aplicar**. Deja sin marcar las que no recuerdes. Para corregir solo el último resultado también puedes pulsar **Indicar qué dije…**. La app conserva la decisión original y aplica los cambios a las pruebas siguientes. Repite con una nota nueva para comprobar si reconoce otras pronunciaciones.

Las tres puntuaciones de frase pueden quedar fuera del intervalo de 0 a 1. Gana la más alta. La columna **Sim.** indica el parecido con tus ejemplos y el asterisco señala un cambio de decisión. La app conserva en memoria los rasgos de las doce pruebas y hasta 32 ejemplos que marques. **Borrar** elimina el historial y los ejemplos de IA Mac. Al cerrar la app también se pierden. La prueba deja intacto el archivo original y no guarda una copia del audio.

El detector usa el codificador multilingüe Whisper tiny y [un clasificador de tres salidas](../../pruebas/README.md). Clasifica sonidos en el Mac, sin transcribirlos, enviar grabaciones ni iniciar consultas. La prueba de voz del asistente es independiente. El detector neuronal no se ha trasladado al ESP32. Para ensayar el algoritmo de la placa usa los perfiles descritos más abajo.

### Incluir el modelo al compilar

Si la app ya muestra **IA Mac** activo, no hace falta descargar nada. El repositorio incluye el clasificador y el código, sin el archivo de pesos de Whisper. En un Mac sin el modelo, la compilación normal conserva el detector de la 1.75C y los modos de tres tomas. Para habilitar el detector, descarga [model.bin de faster-whisper-tiny](https://huggingface.co/Systran/faster-whisper-tiny/resolve/d90ca5fe260221311c53c58e660288d3deb8d356/model.bin) y ejecuta desde la raíz, ajustando la ruta si es necesario.

```sh
CODOL_WHISPER_TINY="$HOME/Downloads/model.bin" ./prototipo/mac/Abrir.command --test
./prototipo/mac/Abrir.command
```

[El conversor](acoustic_model.py) también detecta esa revisión en la caché local de Hugging Face. Comprueba el SHA-256 y extrae 15.266.304 bytes de pesos FP16 al paquete junto a [la licencia](WHISPER-LICENSE.txt). El modelo se expande a FP32 al abrir la app. Para recompilar en el futuro conserva la descarga y facilita de nuevo la ruta si queda fuera de la caché.

## Probar el comparador de la placa

1. Comprueba que la esquina inferior indica **CÒDOL / MAC 1.7.1**. Selecciona la frase que quieras probar. Cada perfil tiene sus propias tres tomas, correcciones, sensibilidad y resultados. El selector sirve para separarlos. El detector compara sonidos y no transcribe lo que dices.
2. Pulsa **Grabar toma 1**, espera a que se indique que el micrófono está activo y di la frase elegida a tu ritmo habitual. Deja una pausa. Repite con las dos tomas restantes, variando un poco el ritmo de forma natural. Se admite una frase de 0,3 a 2 segundos y se espera hasta cinco segundos por toma.
   Si aparece **Tomas diferentes** y se ha guardado una variante, repite la frase con el mismo ritmo sin borrar el perfil. Si las dos últimas tomas coinciden entre sí y difieren de la primera, verás **Dos tomas coinciden**. En ese caso solo falta una toma válida. Si ves **Voz muy baja**, **Audio saturado** o **Frase incompleta**, corrige la causa indicada antes de volver a grabar.
3. Para alternar las dos formas elige el otro perfil y graba también sus tres tomas. Activa **Ambas**. Aparece disponible cuando los dos perfiles están completos. Si solo quieres probar uno, basta con dejarlo seleccionado.
4. Pulsa **Probar frase** y repítela una vez. En cada intento verás la mejor similitud, la segunda y el umbral. Una coincidencia indica que las características acústicas se parecen a las de tus tomas. La puntuación carece de valor como probabilidad o identificación del hablante.
5. En **Ambas**, pulsa **Indicar qué dije…** y marca la frase que pronunciaste. Elige **Ninguna** si hubo una activación equivocada. En un perfil individual confirma solo si el botón **Sí, dije…** nombra la frase exacta que has dicho. Si se activó por error, pulsa **Era otra frase**. Corrige inmediatamente el intento antes de grabar otro, cambiar la sensibilidad o cambiar de perfil. Cada corrección utiliza el último intento válido una sola vez. No se repite la grabación. Si faltó voz, se recortó la señal o la duración quedó fuera de rango, vuelve a probar. El contador conserva las decisiones originales.
6. Con **Probar un minuto** puedes probar varias veces durante un minuto sin volver a pulsar el botón. Deja aproximadamente un segundo de silencio entre frases. El simulador vuelve a escuchar tras cada resultado. Pulsa **Parar escucha** para salir antes de tiempo o corregir el último intento. Esta función solo comprueba la activación y nunca inicia una consulta de IA.

7. Pulsa **Historial** para ver hasta 12 resultados del perfil actual. Las filas indican segundos de audio detectados, las dos mejores similitudes, el umbral aplicado y la decisión original. Un asterisco indica que las correcciones cambiaron esa decisión. Un signo + o − indica qué intentos confirmaste o descartaste. El texto se puede seleccionar y copiar. No incluye grabaciones.

**Cuando usas Ambas.** Cada perfil emplea su propia sensibilidad. Para cambiarla selecciona el perfil individual y vuelve a **Ambas**. El historial combinado indica la decisión y el perfil elegido. Si la frase se rechazó, la referencia es el perfil más parecido. Puedes corregir el resultado indicando cualquiera de las dos frases. Si el otro perfil se activó erróneamente, también recibe un ejemplo negativo. **Ninguna** registra un descarte en ambos perfiles. Esta opción añade otra oportunidad de activación y puede aceptar palabras parecidas. Si solo necesitas una forma de activación, deja seleccionado su perfil.

**Perfil local.** Cada perfil se guarda en memoria con tres plantillas de alta, hasta 16 ejemplos positivos y 16 negativos. El contador al lado de las tomas indica los ejemplos que conserva la app. Una repetición prácticamente idéntica no aporta un segundo voto. Al llenar un grupo se sustituye el ejemplo más antiguo de ese grupo. El micrófono se cierra al terminar y el audio de activación se descarta. En la sección de activación, **Borrar** vacía solo el perfil seleccionado y reinicia el historial combinado. Cerrar la app borra ambos perfiles. Los perfiles de otra sesión o versión no se importan. El ESP32 comparte la comparación base con tres tomas. Las correcciones del simulador se quedan en el Mac.

**Sensibilidad.** Empieza en automático. Al completar el perfil verás el parecido entre las tomas y el umbral base. Cuando el parecido es bajo, el modo automático puede adaptar el umbral base hasta 0,640. Dos variantes distintas que hayas confirmado pueden respaldarse entre sí y permitir un umbral local de hasta 0,620. Si la mejor similitud es menor de 0,840 sigue haciendo falta una segunda coincidencia. El modo sensible limita el umbral base a 0,720 como máximo. El estricto exige 0,840. Cambiar de sensibilidad reinicia el contador de aciertos y conserva las tomas y las correcciones. Para evaluar falsos positivos prueba también «Hola, Coto», «Codo» y «Todo». Consulta las [pruebas reproducibles](../../pruebas/README.md) y las [reglas de decisión](../../firmware/ACTIVACION.md).

## Pantalla y sonido

![Expresiones de Pelusa](../../firmware/graficos/expresiones.png)

- **Ver demo** muestra cómo Pelusa saluda al despertar, escucha, piensa, responde y se duerme. Son doce segundos de animación con volumen simulado, sin grabaciones, sonido ni red. Puedes salir en cualquier momento.
- **Elegir expresión** permite repetir el saludo, ver a Pelusa dormida en el Mac o mantenerla hablando con volumen simulado en **Voz**. Toca a Pelusa para recorrer las siete expresiones. **Simular error** permite probar nueve casos de fallo.
- **21 gestos** y **9 bocas** aparecen debajo de los controles de audio. Elige un gesto para verlo en bucle o una boca para verla fija. Las dos flechas recorren las 30 opciones y el contador indica cuál estás viendo. Toca a Pelusa para salir. El clic derecho sobre ella conserva la galería agrupada por temas. Estos controles quedan desactivados durante la demo, la grabación, la consulta y la reproducción.
- **Probar audio** reproduce tres notas locales. Para probar la sincronía habla con **Grabar prueba** o mira [Pelusa con sonido](../../firmware/graficos/Pelusa-voz.mp4). Durante la reproducción de tu voz o de la respuesta de IA, la app analiza 50 ms de audio alrededor de la posición del reproductor. El halo cálido sigue el volumen de salida y el azul sigue la entrada.
- **Grabar prueba** permite grabar hasta ocho segundos sin IA. Para reproducir la muestra pulsa **Oír mi grabación**. Con **Borrar** debajo de la cara puedes descartarla. Al conectar una sesión de voz se descarta la muestra.
- El indicador superior muestra el estado del micrófono. Si deniegas el permiso, puedes revisarlo en Ajustes del Sistema → Privacidad y seguridad → Micrófono.

| Menú | Animaciones de Pelusa |
|---|---|
| Conversación | Saludar, activar, escuchar, preguntar, pensar, contestar y hablar |
| Emociones | Duda, preocuparse, enfadarse y abrazo |
| Celebraciones | Éxito, cumpleaños, felicitar y regalo |
| Tareas | Calendario, correo y buscar |
| Descanso | Parpadear, respirar y dormir |

Las opciones de **Tareas** muestran únicamente gestos. **Conversación → Hablar** recorre las nueve formas de la boca en una secuencia de ejemplo. El audio real activa las nueve formas según el sonido. El [analizador](../../firmware/main/viseme.c) reconoce indicios de cierre, apertura, cinco vocales y fricción labial. Puede confundir sonidos rápidos o superpuestos. No transcribe lo que dices ni utiliza una llamada adicional a la IA.

## Conoce a Pelusa

Pulsa **Conoce a Pelusa** en la sección **Simulaciones** y usa las flechas o el menú de escenas. **El flequillo** muestra su humor, **Criterio propio** cómo discrepa y **Un mal día** cómo acompaña a quien solo quiere desahogarse. También puedes probar **Buenas noticias**, **Curiosidad** y **Cumpleaños**.

- **Pelusa · Ejemplo escrito** identifica el diálogo de muestra. **Escuchar a Pelusa** usa una voz en español del sistema, con las nueve formas de la boca. Esta selección solo dura mientras esté abierto el panel. Puedes pulsar en la mascota para repetir el gesto.
- **Improvisar en el Mac** envía únicamente la pregunta de la escena al modelo local con el estilo inicial de Pelusa y sin turnos anteriores. La respuesta se identifica como **Pelusa · Apple Intelligence**. Pulsa **Volver al ejemplo** para comparar. Si el modelo no está disponible o falla, se mantiene el ejemplo escrito.
- La prueba no abre el micrófono ni accede a proveedores en la nube o a Empremta. Para usar tu propia voz o un estilo personalizado, cierra el panel e inicia **Manos libres…**.

Durante una conversación, Pelusa puede hacer un gesto de hasta 1,4 segundos al terminar de hablar. Las palabras de su respuesta pueden sugerir un abrazo, una felicitación, un cumpleaños, una duda, una pregunta, un correo o el calendario. La selección usa frases breves, puede equivocarse y deja la cara en reposo o escucha cuando no hay pista. No retrasa la siguiente pregunta. El panel web del simulador permite desactivar estas reacciones mediante el ajuste de gestos.

## Voz y personalidad

Abre **Manos libres…** o **Conectar IA…** para elegir la voz y cómo responde Pelusa. Si ya hay una sesión, pulsa **Parar** si está escuchando y **Desconectar IA** antes de cambiarla.

1. Elige el proveedor. En **Voz** encontrarás las voces en español instaladas y compatibles con **En este Mac**, diez opciones para OpenAI y treinta para Gemini. Las voces de la nube dependen del modelo y de la cuenta. Cambiar de proveedor borra la clave del formulario.
2. Pulsa **Probar voz** para comparar el mismo saludo de Pelusa con distintas voces. **Detener** corta la reproducción. El micrófono permanece apagado. Con Apple la muestra es local. Con OpenAI o Gemini se necesita la clave y la muestra puede consumir crédito. Solo se solicita el saludo fijo, sin personalidad, historial ni acceso a Empremta.
3. En **Personalidad**, elige **Pelusa**, **Serena**, **Chispeante** o **Directa**. Cada opción carga un texto que puedes editar. **Restaurar Pelusa** recupera el original. Admite hasta 900 bytes de texto en UTF-8. El texto guía el tono de las respuestas y deja intactos los límites de acceso a cuentas.
4. Si marcas **Guardar voz y personalidad en este Mac**, la app guarda ambos ajustes por proveedor al iniciar una sesión. El texto se guarda en las preferencias locales. Para retirarlo, desmarca la casilla e inicia una sesión de ese proveedor. Las claves y los permisos de manos libres nunca se guardan en este perfil.
5. Prueba la personalidad en una conversación. Por ejemplo, di «Me ha salido bien la primera prueba de la placa» y después «Ahora me preocupa que la batería dure poco». Comprueba si celebra el avance, adapta el tono y propone un paso útil sin prometer cifras de autonomía.

El [carácter común](../../relay/voices.json) distingue a Pelusa, la asistente, de Còdol, el dispositivo. Puede expresar desacuerdo, explicar sus motivos y sugerir una alternativa. Las bromas sobre su flequillo se reservan para ocasiones ligeras. Los estilos editables ajustan el tono. Si tenías el estilo anterior guardado y quieres la nueva propuesta, pulsa **Restaurar Pelusa**. En los servicios de nube el proveedor recibe el texto de personalidad con cada pregunta. Evita introducir información privada o credenciales.

## Hablar con OpenAI o Gemini

1. Pulsa **Manos libres…** en la pantalla principal o abre [Con_IA.command](Con_IA.command). Aparecerá **Habla con Pelusa**.
2. Elige **OpenAI** o **Gemini** e introduce la clave de API en el campo oculto. Para estos proveedores hace falta Python 3.11 o posterior de Homebrew o python.org. También puedes elegir **En este Mac · Apple Intelligence** sin clave si tienes macOS 26 o posterior, una compilación con Foundation Models, Apple Intelligence disponible, dictado local y voz en español de España.
3. Pulsa **Iniciar manos libres** y concede los permisos de voz y micrófono que solicite macOS. El saludo usa un texto fijo y permite comprobar la salida de voz antes de abrir el micrófono. Si aparece un error, revisa el aviso en pantalla. El proveedor se mantiene hasta que cambies de sesión.
4. Cuando aparezca **Di «Hola Còdol»**, di «Hola Còdol» o «Còdol» y haz una pausa. Espera a **Te escucho**, pregunta «¿Cuál es la capital de Italia?» y deja una pausa al final. Cada intervención puede durar hasta ocho segundos. El micrófono se cierra durante la consulta y la respuesta.
5. Cuando vuelva **Te escucho**, pregunta «¿Qué río pasa por esa ciudad?» sin repetir la activación. Después de 15 segundos sin hablar, se borra el contexto en la app y vuelve la escucha local de la frase. **Parar** cierra el micrófono. Para cambiar de proveedor, usa **Desconectar IA** al salir del modo manos libres.

**Privacidad y consumo.** La activación se detecta en el Mac con IA Mac si está incluida o con el detector de la 1.75C. No verifica quién habla y puede activarse por error. En la nube, el saludo y las preguntas pueden consumir crédito de API. Al iniciar manos libres autorizas el envío automático de cada pregunta de voz, la personalidad y hasta tres turnos anteriores de la misma conversación al proveedor elegido. El borrado del contexto local no controla la retención del proveedor. Con **En este Mac**, la transcripción, la respuesta y la síntesis son locales. Ninguna sesión automática tiene acceso a Empremta.

**Modo manual y Empremta.** Para hacer una consulta suelta, elige **Modo manual** y pulsa **Una pregunta** o BOOT. Confirma los envíos al proveedor. Para preguntar «¿Qué citas tengo mañana?» activa antes **Empremta de solo lectura** con tu token personal. El filtrado de resultados se hace en el Mac. El proveedor puede recibir hasta cuatro resultados breves con remitentes, asuntos, extractos y horarios. Cualquier persona cerca del Mac podría oírlos. La integración no modifica citas, envía mensajes ni realiza búsquedas en segundo plano.

**Pruebas independientes.** **Probar frase** y **Probar un minuto** solo evalúan la activación. **Simular movimientos** usa una escucha ficticia. **Grabar prueba** sirve para comprobar el micrófono. Ninguna inicia una consulta.

La app gráfica pasa las credenciales al proceso auxiliar por un canal privado en memoria. No las guarda en archivos ni las pasa como argumentos o variables de entorno. Al cerrar la app se detiene el servicio. El modo gráfico de voz no abre un puerto de escucha.

Desde esta carpeta ejecuta `./Abrir.command --test-ia` y luego `bash test_dialogue.sh` para comprobar el saludo, cuatro preguntas, el reinicio del contexto y otra pregunta con respuestas simuladas, sin micrófono ni red. Con los [480 clips sintéticos](../../pruebas/amoled175/) también puedes ejecutar `build/1.7.1/Codol.app/Contents/MacOS/Codol --verify-handsfree /tmp/codol/test`. Estos ensayos no miden el acierto con tu propia voz.

### Ajustes de inicio opcionales

Para usar la interfaz anterior de Terminal añade `--terminal`. Este modo usa un servidor en `127.0.0.1` con un token aleatorio y el puerto 8787 por defecto. Por ejemplo, puedes cambiar el puerto y elegir Gemini como opción predeterminada.

```sh
CODOL_PROVIDER=gemini CODOL_VOICE=Sulafat CODOL_PORT=8788 ./prototipo/mac/Con_IA.command --terminal
```

El [servidor de voz](../../relay/README.md) permite elegir `CODOL_VOICE` y `CODOL_PERSONALITY`, y definir `CODOL_MODEL`, `CODOL_TTS_MODEL` para la síntesis Gemini y `CODOL_TIMEOUT` entre 2 y 60 segundos. Si cambias de proveedor, usa un modelo compatible o deja las opciones de modelo sin definir. El único destino admitido para Empremta es `https://empremta.bauber.xyz/mcp`.

### Servidor gestionado por separado

Si ya tienes el servidor de voz en este Mac, inicia la app con el token **local de Còdol**. Usa este método solo si conoces la configuración del servidor. `CODOL_PROVIDER` y `CODOL_PERSONAL` informan a la app de los permisos para que el aviso corresponda con el servicio real. El servidor determina el destino y el acceso efectivo.

```sh
export CODOL_TOKEN="$(python3 -c 'from getpass import getpass; print(getpass("Token local de Còdol > "))')"
CODOL_PROVIDER=openai CODOL_PERSONAL=0 ./prototipo/mac/Abrir.command
unset CODOL_TOKEN
```

Usa `CODOL_PROVIDER=gemini` si corresponde y `CODOL_PERSONAL=1` solo cuando el servidor tenga habilitada la lectura de Empremta. Para otro puerto, indica también `CODOL_PORT`. Si omites la información del proveedor o de los permisos, lee las advertencias de la sesión manual y comprueba la configuración del servidor antes del envío.

## Qué se prueba

- La imagen de 480 × 480 usa [face.c](../../firmware/main/face.c) a través de un puente C. Convierte el mismo RGB565 a color de pantalla del Mac.
- El audio se convierte en memoria a PCM mono de 16 bits a 16 kHz. En estéreo se conserva el canal izquierdo si hay voz útil. Si está casi mudo y el derecho contiene voz claramente más fuerte, se selecciona el derecho durante la toma. Así se evitan cancelaciones por mezcla de canales en oposición de fase. Los perfiles de tres tomas usan [vad.c](../../firmware/main/vad.c) y [kws.c](../../firmware/main/kws.c). El modo continuo procesa las tramas que van llegando y conserva como máximo el segmento en curso y un fragmento de trama.
- La interfaz reproduce estados de producto y permite ensayar fallos. Las pruebas de sonido del Mac no miden el micrófono, altavoz, latencia, calor ni autonomía del equipo físico.

## Verificación

Desde la raíz del proyecto, el primer comando genera el paquete sin abrirlo. El segundo recompila y ejecuta pruebas con señales sintéticas sin abrir ventanas, activar el micrófono, reproducir sonido ni usar la red.

```sh
./prototipo/mac/Abrir.command --build
./prototipo/mac/Abrir.command --test
```

Para verificar la selección del proveedor, el consentimiento, la ocultación de secretos y el cierre de sesión sin llamar a servicios externos, ejecuta el siguiente comando desde la raíz.

```sh
(cd prototipo/mac && python3 -B -m unittest -v test_session)
```

Si hay voces instaladas en macOS, `python3 prototipo/mac/voces.py` ejecuta también un ensayo con voces sintéticas. Genera las muestras en una carpeta temporal sin reproducir sonido.

Se comprueban PWR, BOOT, el formato del resumen, las siete expresiones, los 21 gestos, las nueve bocas, las etapas y el volumen de la demo, la conversión PCM, el límite de ocho segundos, el formato WAV, el detector de actividad, el alta de tres muestras, la separación de dos frases, el cambio de perfil, el historial y las correcciones positivas y negativas, el borrado y la validación del intercambio con el servidor. La prueba interactiva de voz real requiere el permiso del usuario.
