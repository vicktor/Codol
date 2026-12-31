# Còdol · Waveshare ESP32-S3-Touch-AMOLED-1.75C

Firmware de prototipo para la **1.75C de 32 MB de flash y 8 MB de PSRAM**. Las referencias [33691 y 33692](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75C) llevan la misma placa. Solo la primera incluye batería. Comprueba la «C» de la referencia en el aparato antes de instalar. La BOX, la A2 y otras pantallas redondas tienen conexiones diferentes.

**Estado de validación** · Las pruebas automatizadas se ejecutan sin placa. Queda probar en la unidad real el encendido, la interrupción del táctil, los códecs, la voz, el enlace HTTPS, la fluidez y el consumo. Guarda la copia de fábrica.

| Situación | Qué hace Pelusa |
|---|---|
| USB conectado, incluso con la batería llena | Saluda, respira y parpadea. Espera «Hola Còdol», «Còdol» o un toque. No se duerme por inactividad. |
| Solo batería | Apaga el panel, detiene el audio y entra en reposo profundo. Un toque despierta la placa y abre una consulta sin frase previa. Espera el tono antes de hablar. |
| Consulta | Escucha hasta una pausa o un máximo de 8 s de audio. Un toque durante la escucha cancela. |
| Respuesta | Anima el halo y estima las nueve formas de la boca del audio del altavoz. Con conversación en USB puede abrir otro turno. |
| Cambio de alimentación | Al quitar el cable se cierra la escucha de fondo y se cancela el seguimiento. En reposo comprueba el USB cada 4 s. |

## Còdol OS 0.3

[![Escucha, iluminación y lavadora en la versión 0.3](https://raw.githubusercontent.com/vicktor/Codol/main/pruebas/amoled175/OS03.png)](https://github.com/vicktor/Codol/blob/main/pruebas/amoled175/os03.sh)

- **Preparación**. Actualiza el [servidor](https://github.com/vicktor/Codol/tree/main/relay) y [Mi Còdol](https://github.com/vicktor/Codol/tree/main/android) antes de activar las funciones nuevas. Opcionalmente, el artefacto **Codol-Instalador-USB-Web** de Actions contiene la página para el servidor. El firmware se instala por USB como se indica más abajo. Cada equipo necesita su propia invitación o su propio token.
- **Configuración**. Con USB, mantén PWR 2,5 s y enlaza Android. En Empremta descarga el catálogo y elige una paleta y una personalidad. El paquete permite activar el asistente, la memoria y el filtro de voz de forma independiente. Revisa los permisos y pulsa BOOT en la placa. Los ajustes se conservan en NVS. Si lo activas, vuelve a entrenar tu frase para que el filtro aprenda tu intervalo de tono. Necesita tres tomas útiles y puede rechazar voces válidas o aceptar otras parecidas. Borrar la frase elimina también esos rasgos.
- **Casa**. Activa el asistente y pregunta después del tono. Si se propone una acción, lee la pantalla. Suelta los botones y pulsa BOOT una vez para confirmarla dentro de 15 segundos. Tocar, quitar el cable o dejar caducar la pregunta descarta la propuesta en la placa. Una vez enviada, una interrupción puede impedir que se reciba el resultado. Comprueba el estado antes de repetir. No se repite automáticamente una orden.
- **Lavadora**. El servidor comprueba las muestras. En Android activa el reenvío del fin de ciclo y en la placa las sugerencias de Pelusa. El aviso requiere la aplicación abierta, BLE conectado, USB, reposo en la pantalla de inicio y estar fuera del horario silencioso. Android puede recuperar el aviso pendiente si Còdol estaba ocupado. El uso periódico en el móvil es opcional y Android puede aplazarlo.
- **Energía y privacidad**. En batería se mantiene la consulta única por toque. El asistente doméstico, la escucha continua, el enlace BLE y el mantenimiento se reservan al USB. Las consultas de memoria personal requieren además el permiso de memoria, el modo personal con una fuente autorizada y el móvil enlazado. La placa no sondea Home Assistant. Con el reloj sincronizado, tras 30 segundos de inactividad en USB se reduce el brillo al 5 % entre las 22 h y las 6 h. Las caricias y la última felicitación se recuerdan en RAM de RTC durante el reposo profundo, sin escribir la flash por fotograma. La pérdida de alimentación borra ese estado transitorio.
- **Compatibilidad**. El saludo BLE pasa a 3. Se mantiene la estructura de diagnóstico de la 0.2. Los mensajes de 20 bytes K (aspecto, personalidad y permisos) y H (fin de lavado) solo se aceptan por el enlace cifrado. El permiso de asistencia empieza desactivado. Los perfiles descargados son datos de color y estilo, sin código ejecutable.

## Còdol OS 0.2

[![Dieciséis vistas dibujadas por el firmware con datos de ejemplo](../pruebas/amoled175/OS02.png)](../pruebas/amoled175/OS02.png)

La imagen se genera con el código C del ESP32-S3 y el mismo escalado de la placa. Los datos son de prueba. Puedes repetirla con `bash pruebas/amoled175/os02.sh` desde la raíz.

### Primera prueba en la mesa

1. Instala el [kit estándar de la 1.75C](https://github.com/vicktor/Codol/actions/workflows/amoled175.yml) por USB con las instrucciones de abajo. Empieza en eco si aún no has configurado el servidor. Verás a Pelusa y podrás oír tu propia voz.
2. Desliza hacia arriba y recorre el menú en horizontal. En Diagnóstico, revisa la memoria, toca los colores y prueba los dos canales de entrada, la inclinación, el giro y los tonos. El sensor de temperatura mide el chip. La temperatura exterior procede del parte meteorológico.
3. Mantén PWR 2,5 s y enlaza [Mi Còdol 0.2 para Android](https://github.com/vicktor/Codol/tree/main/android). Compara las cifras de ambos dispositivos. Sincroniza la hora y lee los ajustes de la placa antes de editar el perfil. Solo una nueva pulsación de BOOT confirma los ajustes, la red o un entrenamiento solicitado por el móvil. Tocar la pantalla los cancela.
4. Si vas a usar IA, actualiza primero el [servidor de voz al protocolo v2](https://github.com/vicktor/Codol/tree/main/relay). Configura la opción 2 del instalador. Prueba «Hola Còdol», espera al tono y pregunta «¿Cuántos huevos hay en una docena?». Cuando veas **TE ESCUCHO**, pregunta «¿Y en dos?» sin repetir la activación.
5. Quita el cable. La placa cierra el enlace, apaga la pantalla y entra en reposo al terminar la actividad. Toca para preguntar una vez. Para abrir las apps sin consulta usa PWR corto o levanta e inclina la placa con el perfil que admite el gesto.

### Navegar con un dedo

| En la pantalla de inicio | Qué ocurre |
|---|---|
| Hacia arriba | Abre tres páginas de aplicaciones. Desliza a los lados para cambiar de página o pestaña. |
| Hacia abajo | Abre Control. Toca las barras de brillo y volumen o los accesos a micro, enlace, panel y escritorio. |
| Hacia la izquierda | Abre el último parte del tiempo o una demostración identificada como tal. |
| Hacia la derecha | Abre Avisos. Toca un aviso entrante para ver las acciones disponibles. |
| Tocar brevemente | Abre el micrófono para una pregunta si está habilitado. Durante la conversación, toca para cancelarla. |
| Doble toque | Regresa a Pelusa durante 15 s desde las vistas que admiten doble toque. En la calculadora, la alarma y el panel de control cada toque actúa de inmediato. |
| Acariciar de un lado al otro | Pelusa responde con un abrazo en USB. |

En una aplicación, desliza hacia abajo para volver al inicio. Toca el título para volver al menú. Tras 8 s de inactividad en batería se cierra la vista y se vuelve al reposo. En USB se vuelve al escritorio a los 40 s.

**Escritorio.** Elige Pelusa, Reloj, Ambiente, Trabajo, Información o Noche. El reloj tiene tres diseños y zona secundaria. La zona que envía Android es el desplazamiento UTC de ese momento. Vuelve a sincronizar al viajar o al cambiar el horario de verano. Las vistas estáticas reutilizan la imagen de la AMOLED y el brillo se atenúa a los 30 s de inactividad. Las reacciones de Pelusa aprovechan la hora, el último parte, el nivel de sonido y los gestos. Las sugerencias recibidas del móvil son opcionales y respetan las horas de silencio.

**Herramientas locales.** Hay dos cuentas atrás independientes y un cronómetro en la tercera pestaña, alarma diaria con repetición a los cinco minutos, Pomodoro de 25 y 5 minutos, calculadora con tres decimales y calendario. Cada bloque de concentración requiere iniciar el siguiente. El cronómetro y los plazos relativos sobreviven al reposo profundo, pero se pierden al cortar la alimentación o reiniciar para mantenimiento. El ajuste diario se guarda en flash. La hora debe estar sincronizada. Las alarmas aprovechan la comprobación de USB ya existente cada 4 s y el arranque añade latencia. Boca abajo se silencian y se dan por atendidas. Una operación que ocupe todo el minuto de la alarma puede impedir el aviso. No dependas de este prototipo para alarmas críticas.

**Con el teléfono enlazado.** Puedes ver hasta tres citas, tres tareas, una nota y la previsión. Marcar una tarea en la placa solo afecta a esa sesión. Las notas y tareas se borran de la placa al cerrar el enlace. Para reproducir, cambiar de pista o localizar el móvil, habilita los controles en Android. Los avisos visibles caducan a los 10 s. Si el aviso permite respuesta y Android la habilita, toca **Dictar**, habla tras el tono y revisa el borrador en el móvil. Solo Android puede enviarlo tras tu confirmación. El límite es de 56 bytes para respuestas y 192 para notas dictadas en la placa. El dictado requiere la ruta `/dictate` del servidor y simplifica los acentos.

### Conversación y privacidad

La frase de activación se compara localmente. Con IA y conversación continua en USB, tras una respuesta audible tienes 15 s para empezar el siguiente turno y hasta 8 s de audio por pregunta. El servidor conserva hasta tres turnos anteriores en memoria durante un máximo de 60 s de inactividad. El audio de una consulta se envía al proveedor configurado y puede generar coste. Una despedida reconocida, un toque, el silencio prolongado, el modo privado o retirar USB cierran la conversación. La cancelación no puede recuperar datos ya transmitidos. Desactiva «Conversación continua con USB» si solo quieres una pregunta por activación.

El servidor valida la respuesta completa del proveedor antes de entregar bloques de audio. En USB la placa puede reproducirlos durante la descarga. El detector de interrupciones estima el eco dominante del altavoz y busca voz residual. Si detiene la respuesta se oye un tono. Formula la pregunta después del tono. El trozo que interrumpió a Pelusa se descarta. La precisión con reverberación queda por medir. Con batería se apaga la radio tras descargar y se enciende únicamente la salida para reproducir.

En Android puedes elegir sensibilidad, revisar el último resultado y corregirlo durante 15 s. La corrección ajusta el umbral de esa sesión con límites. Los tres ejemplos de entrenamiento se guardan aparte. Evalúa aciertos y falsas activaciones por separado. La puntuación del clasificador y la similitud del perfil personal usan escalas distintas.

**Empremta.** El acceso está desactivado inicialmente. Requiere el servidor configurado, la selección de agenda o correo en los ajustes, USB, el móvil enlazado y confirmación física. Las preguntas manos libres y los dictados no consultan esas fuentes. Las consultas personales se procesan de una en una y sin historial. La autorización del dispositivo no identifica al hablante. Usa una instancia privada del servidor y un token exclusivo.

**Red y mantenimiento.** La red enviada desde Android se guarda en NVS tras confirmar con BOOT. «Restaurar red del instalador» elimina la preferencia. Volver a instalar por USB con ajustes nuevos de red, voz o eco invalida la preferencia anterior. Una actualización OTA o de firmware sin configuración la conserva. Las credenciales de este prototipo permanecen sin cifrar en la flash. Cambia las contraseñas y revoca el token antes de entregar la placa a otra persona.

En USB abre mantenimiento, introduce el PIN en [codol.local](http://codol.local) y descarga el diagnóstico JSON. Contiene una instantánea numérica anterior al reinicio y la señal Wi-Fi de mantenimiento. Omite audio, texto, claves e identificadores personales. Los sondeos y tiempos estimados sirven para comparar perfiles. Para saber cuántas horas dura la batería hay que medir una descarga real.


## El tiempo y los avisos en la pantalla de la 1.75C

![Siete escenas, PIN ficticio y correo de ejemplo dibujados por el firmware](../pruebas/amoled175/Codol-Android.png)

El ESP32-S3 calcula la luz, el relieve, las nubes, la niebla y las gotas en C. Reutiliza el cuadro RGB565 de Pelusa. Android transfiere los datos del parte en 20 bytes. Las imágenes de arriba se han generado con el código de dibujo en ordenador. El PIN y el correo son ejemplos.

1. Con Pelusa en espera, pulsa **PWR 1,5 s**. Toca para recorrer lluvia, niebla, sol, nubes, tormenta, nieve y noche. Con un parte reciente verás primero la ciudad abreviada y la hora local del dato. Un toque entra en la demostración. PWR corto cierra la vista.
2. Para obtener un parte, conecta USB y mantén **PWR 2,5 s**. Suelta antes de 4 s. Abre Mi Còdol para Android, pulsa **Conectar** e introduce el PIN de la placa si Android lo pide. Comprueba el segundo código en ambas pantallas. Cancela si difieren. El plazo completo son 90 s. El micro se pausa durante el enlace.
3. En Android busca una ciudad y envía el parte. La temperatura y la sensación térmica están en °C, la humedad en %, la lluvia de los últimos 15 minutos del modelo en mm y el viento en km/h. Conservamos ciudad abreviada y datos en memoria RTC hasta 30 minutos desde la recepción. Los avisos desaparecen a los 10 s o al tocarlos. Poner la placa boca abajo cierra el enlace.
4. Sin USB se desactiva el enlace. La vista del tiempo dura 5,5 s por escena, sin abrir el micro ni arrancar la radio. Si la placa está dormida, despiértala primero con PWR corto. En USB la escena dura 18 s. Las pausas entre cuadros apuntan a 8 y 15 fps respectivamente. Faltan medidas reales de consumo, fluidez y coexistencia con voz y Wi-Fi.

Si ya habías compilado una versión sin Bluetooth, vuelve a generar sdkconfig desde sdkconfig.defaults para activar NimBLE. Guarda antes cualquier ajuste local. Prueba emparejamiento, cancelación, pérdida de USB, reconexión y avisos ficticios antes de permitir datos privados. El enlace BLE permite mostrar datos en pantalla. El mantenimiento y la actualización firmada siguen en codol.local.

## Botones PWR y BOOT

Con la pantalla de frente, PWR es el botón superior y BOOT el inferior. Espera al arranque para usar BOOT. Mantenerlo pulsado al conectar el cable o reiniciar puede activar el modo de programación. Una pulsación corta se reconoce unos 350 ms después de soltar para dar tiempo a un segundo clic.

| Botón | Resultado |
|---|---|
| PWR | Despierta la pantalla durante 8 s con batería, sin activar el audio ni la red. Muestra el porcentaje estimado por el AXP2101 si detecta una batería y una lectura válida. Un signo + indica carga. También cancela una consulta. |
| Doble PWR | Silencia el micro o permite volver a usarlo. La elección se guarda y se conserva al girar la placa o reiniciarla. En USB se reanuda la escucha al quitar el silencio. |
| PWR entre 1 y menos de 2 s | En espera, abre el último parte del tiempo. Sin datos recientes, muestra una escena marcada DEMO. |
| PWR entre 2 y menos de 4 s | Con USB y en espera, abre o cierra la sesión de Mi Còdol para Android. Suelta hacia los 2,5 s. |
| PWR durante 4 s | El AXP2101 puede cortar la alimentación aunque la aplicación esté ocupada. Evita pulsarlo durante la instalación. Después del apagado enciende con PWR. |
| BOOT | Si hay una confirmación pendiente, responde a esa petición. Mientras escucha, cancela. En espera, inicia una consulta. Si hay acceso personal configurado y el móvil enlazado, solicita otra pulsación para autorizarlo. |
| Doble BOOT | Con USB y Android enlazado, solicita confirmación para el resumen de hoy de Empremta. Se reproduce en voz alta aunque el micro esté silenciado. Con volumen cero solo muestra los datos permitidos. |
| BOOT desde 1,2 s y menos de 3 s | Avanza por la galería en espera con USB. |
| BOOT desde 3 s | Al soltarlo en espera con USB, abre el modo de mantenimiento para [codol.local](http://codol.local). |

El resumen requiere la opción 2 del instalador, el [puente actualizado con Empremta](https://github.com/vicktor/Codol/tree/main/relay#consultar-empremta) y que el proxy permita `POST /summary`. Usa el mismo token de la voz. La consulta se hace al pulsar, sin grabar ni consultar en segundo plano. Los recuentos corresponden a los datos sincronizados. «Parcial» indica que podrían faltar elementos. La locución se oye en voz alta. Coloca Còdol boca abajo para interrumpirla.

**Ensayar una confirmación**. Con USB, avanza a un gesto de la galería y mantén la pantalla pulsada 2–5 s. Al soltar verás «DEMO CORREO» o «DEMO CITA» según la posición. Pulsa BOOT una sola vez para aceptar. Tocar, pulsar PWR, poner la pantalla boca abajo, quitar el USB o esperar 15 s cancela. Estas dos demostraciones conservan intacta la cuenta. El borrado del perfil y la instalación OTA sí tienen efecto real. La OTA tiene su propio plazo dentro de la sesión de mantenimiento.

Puedes probar las pulsaciones con el ratón o con **Botones ▾** en el [simulador del Mac](https://github.com/vicktor/Codol/tree/main/prototipo/mac#probar-pwr-y-boot). En **Simular movimientos** se usan ejemplos locales.

## Gestos al responder

Al cerrar el último turno, con alimentación USB, gestos activos y volumen audible, el [servidor de voz](../relay/) puede indicar una reacción al terminar la respuesta. Pelusa conserva la sincronización de la boca mientras habla y después muestra un gesto breve de abrazo, felicitación, cumpleaños, duda, pregunta, correo o calendario. Dura hasta 1,4 segundos y permite seguir escuchando la activación. En batería se mantiene el reposo al acabar el audio. El resumen del día conserva su propia pantalla.

Para probarlo en la placa, habilita **Gestos** y pregunta por una celebración. Verifica que la boca se mueva mientras habla, que el toque y los botones interrumpan la reacción, y que al quitar USB se respete el reposo. La elección del gesto depende de las palabras de la respuesta. La cabecera de gesto es opcional en el servidor v2. Queda por medir el comportamiento y el consumo en la 1.75C real.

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

Poner la placa boca abajo detiene la captura y la reproducción. Si ya se envió una pregunta, el gesto no puede retirarla del servidor. Si falla el sensor, el toque y el USB siguen disponibles salvo que hubiera un silencio de privacidad pendiente de confirmar.

Puedes probarlo ahora en el [simulador de Mac](../prototipo/mac/) con **Simular movimientos**. Usa el mismo clasificador y las mismas transformaciones de Pelusa, con aceleraciones sintéticas. En esa pantalla el Mac no abre el micrófono.

### Consumo y validación del despertar

El [esquema de la 1.75C](https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75C/blob/82f19733b9480e1c5f4fd843e996497605f286be/hardware/schematic/ESP32-S3-Touch-AMOLED-1.75C-schematic.pdf) enlaza QMI_INT1 con GPIO21. El táctil sigue en GPIO11. Los dos están configurados como entradas de despertar EXT1 por nivel bajo. Se mantiene la comprobación de USB cada 4 s. Aprovecha ese arranque para comprobar también el indicador de movimiento retenido. Si INT1 queda bajo se omite esa entrada para evitar un bucle de reinicios. No se toca GPIO38, usado por la pantalla.

El [QMI8658C](https://files.waveshare.com/wiki/common/QMI8658C.pdf) mantiene apagado el giroscopio salvo para una lectura de diagnóstico en USB. En reposo usa detección de movimiento a 11 Hz, umbral inicial de 150 mg y tres muestras de inhibición. En uso el acelerómetro funciona a 128 Hz. Tras varios movimientos descartados seguidos se suspende temporalmente el despertar por movimiento hasta 15 intervalos del temporizador, unos 60 s. Durante esa pausa se conserva el toque. El gasto típico de referencia del sensor a 11 Hz es 35 µA a 1,8 V y 25 °C según la tabla 14. La placa alimenta el sensor a 3,3 V. Hay que medir la placa completa, los arranques y el tiempo encendido.

Los tres kits usan el mismo instalador. El archivo `perfil.txt` identifica la configuración. Los botones y el táctil se mantienen en los tres.

| Kit | Despertar al levantar | Pantalla | Para qué sirve |
|---|---|---|---|
| **Codol-AMOLED-1.75C** | Sí | 80 MHz y sincronización TE | Primer ensayo de voz con Pelusa |
| **Codol-AMOLED-1.75C-solo-toque** | No | 80 MHz y sincronización TE | Aislar el consumo del despertar por movimiento |
| **Codol-AMOLED-1.75C-40MHz** | Sí | 40 MHz y temporizador | Comparar la fluidez o recuperar la imagen si hay interferencias a 80 MHz |

Al compilar, pasa a `idf.py` las opciones `-DCODOL_LIFT=ON -DCODOL_SYNC=ON` antes de `build`. Cambia la primera a `OFF` para el segundo perfil o la segunda a `OFF` para el tercero. CMake guarda la elección entre compilaciones.

1. Mide los dos perfiles de 80 MHz en la misma placa, a batería y en modo eco. Repite con la misma carga y temperatura, primero una hora en la mesa sin tocar y luego una hora con el mismo número de consultas y desplazamientos. Registra los mAh de cada periodo. Conserva la primera copia de fábrica al cambiar de paquete.
2. Prueba 20 levantamientos con inclinación, 20 desplazamientos horizontales, 20 toques desde reposo, un trayecto en el bolsillo y un minuto de vibraciones. Registra falsos encendidos, aciertos y tiempo hasta ver a Pelusa. Si el encendido tarda sistemáticamente unos 4 s, revisa INT1 y el cableado de tu revisión.
3. Para 72 h con 400 mAh utilizables, la suma del consumo de reposo y las interacciones debe quedar por debajo de 133,3 mAh diarios. Verifica el resultado con una descarga de uso real. No hay autonomía medida todavía.

### Qué hemos contrastado con otros proyectos

- [figOS · placa y despertar](https://github.com/lcoutodemos/figOS/blob/b82f0420d1c4a9c386278a0101a6349d3eb4d0fb/components/figos/core/board.c#L191-L202) confirma el inversor de PWR en GPIO3, activo alto, y BOOT en GPIO0, activo bajo. figOS usa sueño ligero. En Còdol usamos EXT0 para PWR y compartimos EXT1 entre BOOT, el táctil y, si está activado, el acelerómetro. El muestreo de botones se detiene antes del sueño profundo. Hay que medir el consumo de EXT0 y el tiempo del primer doble clic tras despertar. El porcentaje de batería se lee al pulsar PWR, sin sondeo periódico de ese registro.
- [bog.cool · control de BOOT](https://github.com/mitcr006/bog.cool/blob/66ca27e77a141cea2d8594edabf2bb632126010e/main/core/input.c#L245-L283) comprueba ambos flancos durante 30 ms y espera 350 ms para resolver el doble clic. Aplicamos estos intervalos y evitamos que una pulsación mantenida al arrancar autorice una acción.
- [OpenAI Live ESP32 · audio](https://github.com/openai/openai-live-esp32/blob/4d7aacd963479d09f14b685946e8e4d0c42b8fa2/components/live_esp32/live_esp32.cpp#L695-L705) separa el silencio de la sesión de voz y pone a cero la entrada antes de codificar. Aquí cerramos la captura y abrimos solo la salida para leer el resumen. Conservamos el puente de voz y las conexiones propias de la 1.75C.

Como referencia para el primer ensayo, [figOS registra 29,7 fps](https://github.com/lcoutodemos/figOS/blob/b82f0420d1c4a9c386278a0101a6349d3eb4d0fb/design/os/performance.md#L80-L88) en una escena animada con QSPI a 80 MHz y sincronización con el refresco. El firmware principal adopta esos 80 MHz. Solo envía las zonas modificadas mientras habla. [El controlador](main/refresh175.c) usa la señal de refresco del panel en GPIO13 y [el planificador](main/pace175.h) inicia un cuadro cada dos refrescos. Tras dos cuadros demasiado lentos pasa a tres refrescos y recupera el ritmo al encadenar tres cuadros ligeros. La interrupción se desactiva fuera de los periodos de voz. Si la señal se pierde, sigue dibujando mediante el temporizador. El reloj del bus sigue a 80 MHz hasta cambiar de kit.

Se han adaptado partes de [board.c](https://github.com/lcoutodemos/figOS/blob/b82f0420d1c4a9c386278a0101a6349d3eb4d0fb/components/figos/core/board.c) y [os.c](https://github.com/lcoutodemos/figOS/blob/b82f0420d1c4a9c386278a0101a6349d3eb4d0fb/components/figos/sys/os.c#L817-L850) para el lector de batería, la señal de refresco y el ritmo de dibujo. Los kits incluyen [la licencia](third_party/figos/LICENSE) y [los créditos](third_party/figos/NOTICE). Conservamos la transferencia DMA de ESP-IDF 5.4.2 y el reposo profundo. El firmware no requiere instalar el sistema operativo de figOS.

Para comprobarlo busca `TE activo` y `periodo_us` en la salida serie durante una frase de varios segundos. Mide por separado los tiempos de dibujo y de envío del halo, la boca y el cuerpo. A 30 fps hay 33,3 ms por cuadro. El planificador intenta reservar un 20 % del intervalo para otras tareas, así que el objetivo conjunto es 26,7 ms.

En [las pruebas de reposo de figOS](https://github.com/lcoutodemos/figOS/blob/b82f0420d1c4a9c386278a0101a6349d3eb4d0fb/design/os/power.md#results) el indicador de batería bajó un punto en 2 h 17 min. Una sola variación del indicador es insuficiente para predecir la autonomía de Còdol. Mide la corriente en reposo y los mAh de cada interacción con ambos perfiles antes de estimar las 72 h.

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

Con la opción **2**, introduce el SSID de 2,4 GHz, la contraseña WPA2, la URL completa que termina en `/voice` y el token del puente de 32 a 128 caracteres. Las entradas no se muestran. Las claves de OpenAI, Gemini y Empremta se quedan en el servidor. Para cambiar de proveedor desde Android, configura ambas claves y activa `CODOL_ALLOW_PROVIDER_SWITCH=1` en el servidor. La configuración de red y el token se guardan **sin cifrar en la flash**. Usa un token revocable y retíralo antes de compartir el dispositivo. Para borrar estos datos de Còdol usa la opción 1.

El [acceso personal](https://github.com/vicktor/Codol/tree/main/relay#consultar-empremta) está desactivado por defecto. Permite preguntar por correos y citas sincronizadas en una cuenta. Actívalo solo en un lugar privado. La frase de activación no identifica a la persona. Cualquiera cerca de la placa podría pedir y oír información personal. El panel web no gestiona estas credenciales.

La detección de frase es local. El turno posterior al tono se manda al servidor solo con IA configurada y puede tener coste. Una activación accidental también puede abrir ese turno. Toca para cancelarlo antes de terminar la frase. La placa muestra **ESCUCHO IA**, **CONSULTA IA** y **VOZ IA**. En modo local indica **ECO**. La Wi-Fi se activa para la consulta y se detiene después. En USB el seguimiento de conversación es opcional. En batería cada pregunta es independiente. El audio es mono a 16 kHz, con hasta 20 s de respuesta. El prototipo usa un canal para voz y mide ambos en diagnóstico. La señal captada mientras habla Pelusa se descarta después de analizar la interrupción.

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
3. Cuando veas **FIRMA VALIDA** en la placa comprueba la versión. Deja los botones libres al menos un cuarto de segundo y pulsa **BOOT** una sola vez, brevemente. Una pulsación anterior, larga o doble no confirma. Para cancelar antes de confirmar usa el navegador o toca la pantalla. Mantén la alimentación durante la instalación. Al reiniciarse se cierra la web.
4. El primer arranque comprueba el gestor de energía, NVS, la PSRAM, el controlador táctil y una transferencia a la pantalla. Si falla antes de validar, el [cargador de ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/v5.4.2/esp32s3/api-reference/system/ota.html) permite recuperar la versión anterior al reiniciar. Este diagnóstico no prueba el altavoz, la IA ni la calidad del reconocimiento. Comprueba el número de versión abriendo el panel de nuevo. Si fuera necesario, reinstala el kit por USB.

**Comparar autonomía**. Los tres kits de una misma ejecución de GitHub Actions comparten número de versión. Puedes alternar por OTA entre el perfil con levantamiento y el de solo toque en cualquier orden. Si solo quieres desactivar el gesto, basta con cambiar el ajuste del panel en el perfil con levantamiento.

La clave privada P-256 se genera en el Mac en `~/Library/Application Support/Codol/ota/propietario.pem`. Conserva una copia privada y segura de esa carpeta. Solo la pública se carga en la placa. Nunca subas la privada a GitHub ni la envíes al navegador. Si se pierde, puedes volver a provisionar la placa por USB. El panel usa HTTP local sin cifrado. No abras puertos al exterior. El PIN y el token temporal limitan el acceso, y para seleccionar el firmware hacen falta la firma del propietario y la confirmación física. No se activan Secure Boot ni el cifrado de la flash. Las credenciales de Wi-Fi siguen guardadas en claro en la placa.

Para ensayar la operación sin hardware usa el [simulador de Mac](../prototipo/mac/#panel-web-y-actualizaciones-de-prueba). Antes de depender de la OTA, prueba en una placa de desarrollo la cancelación, la pérdida de USB durante el envío y la recuperación de un arranque fallido. No se ha realizado una actualización física todavía.

## Ver las animaciones en la placa

Con Pelusa en espera y el USB conectado, mantén **BOOT** unos 1,5 s y suéltalo para avanzar por los 21 gestos y las 9 bocas. Hazlo después del arranque. Tras 6 segundos sin pulsar, vuelve la escena normal. La frase de activación y el toque directo siguen disponibles en la galería. En espera, los rótulos desaparecen a los 10 segundos para evitar texto fijo en la AMOLED. Pelusa sigue visible.

## Personalizar la activación en USB

El detector de serie está entrenado para ambas formas. Es un clasificador pequeño de la placa, diferente del modelo de Whisper del Mac. Si falla con tu voz puedes probar un perfil personal.

- Con el micro activo y fuera de la galería, mantén pulsada la pantalla entre 2 y 5 segundos. Suelta y di la misma frase tras cada tono. Los tres puntos muestran el progreso. Evita mezclar «Còdol» y «Hola Còdol».
- Al completar tres tomas se guarda el perfil local en lugar del detector de serie. Una toma rechazada se repite. Un toque breve cancela el entrenamiento y recupera el perfil anterior. El perfil guarda características acústicas, sin grabaciones completas.
- Para eliminar el perfil personal y volver a las dos frases del detector de serie, mantén pulsada la pantalla 7 s y suelta. Comprueba que ves «BORRAR PERFIL» y confirma con una pulsación corta de BOOT. El ajuste de Wi-Fi se conserva.

## Pruebas que faltan en la placa

Comprueba PWR y BOOT desde reposo y tras encender con batería. Alterna clics cortos y dobles, repite al conectar USB y verifica que el silencio manual sobrevive al apagado. Ensaya la salida del panel y el apagado de 4 s con y sin USB, fuera de una actualización.

1. Comprueba primero la respuesta táctil, el tono y el eco. Verifica que la imagen aparece centrada y sin franjas. Con USB, espera más de un minuto para confirmar que Pelusa sigue visible.
2. Con la batería original instalada según Waveshare, quita el USB. Tras apagarse la pantalla, prueba veinte toques separados y cuenta los que abren una consulta al primer toque. Espera el tono antes de hablar. Prueba también el retorno a USB sin tocar la pantalla.
3. Haz veinte pruebas de cada frase y deja el dispositivo junto a una conversación en modo eco para contar falsas activaciones. Anota distancia, ruido y tipo de perfil. El registro serie muestra el detector, su puntuación y la decisión.
4. Con voz de varios segundos, revisa `fps_voz`, `dibujo_us` y `entrega_us` en el registro. Se solicitan 30 fps en voz y 10 en pausa. Un cuadro de 466 × 466 tiene 217.156 píxeles. La actualización del halo usa 103.960, un 48 %. La cadencia real depende de la placa.
5. Mide el consumo en el lado de la batería durante varios ciclos completos, incluidos los arranques de comprobación y el uso de voz. Una batería nominal de 500 mAh exigiría como máximo **6,94 mA de media** para 72 h ideales, o **5,56 mA** utilizando el 80 %. El consumo y la autonomía aún no se han medido. No se modifican los ajustes de carga.

## Desarrollo

[Conexiones y ejemplos originales de Waveshare](https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75C/tree/82f19733b9480e1c5f4fd843e996497605f286be). La aplicación usa ESP-IDF 5.4.2 y esp_codec_dev 1.5.4. I²C en SDA 15 y SCL 14, CO5300 por QSPI a 80 MHz o 40 MHz en el perfil de comparación, CST9217 con interrupción en GPIO11, AXP2101 para detectar VBUS, ES7210 y ES8311 por I²S. El temporizador de reposo comprueba VBUS antes de iniciar la pantalla, audio, red o almacenamiento de perfiles. El firmware no utiliza el indicador de carga como sustituto del cable.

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
