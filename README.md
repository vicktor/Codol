# Còdol

Prototipo de asistente de voz con ESP32-S3, pantalla circular táctil y un perfil de activación entrenable en el propio dispositivo. En el reverso de la placa figura **bauber.xyz 2027**.

## Còdol OS 0.3 · Pelusa en el Pixel y en casa

[![Escucha con el aspecto Menta, confirmación de una luz del salón y aviso de fin de lavado](pruebas/amoled175/OS03.png)](pruebas/amoled175/os03.sh)

Tres pantallas de la 1.75C generadas con el código del firmware y datos de prueba. Puedes ensayar con [Mi Còdol para Android](android/) mientras llega la placa.

1. Abre **Inicio → Abrir simulador**. Prueba **Hablar**, el cambio USB/batería, los botones, el movimiento, las animaciones y **Probar aviso de lavadora**. Sin cuenta, el micrófono funciona en eco local.
2. Sigue la [guía de Empremta y casa](android/HUB03.md) para vincular un [servidor privado](relay/). Escanea el QR en **Empremta** y pulsa **Activar IA** en el simulador. Con USB simulado, activa **Hola Còdol** y espera al tono. El teléfono y la placa tienen credenciales revocables independientes.
3. Con las fuentes autorizadas, prueba «¿Qué tengo hoy?» o «¿Qué hablamos ayer sobre el proyecto?». La lectura de datos personales se autoriza por consulta. Las notas y los recordatorios aprobados se guardan en la instancia privada. Los borradores de respuesta se revisan y envían desde Android.
4. Si tienes Home Assistant, configura primero las entidades permitidas. Prueba «Enciende la luz del salón», «Sube la persiana del salón», «Pon el termostato del salón a 21 grados» y «¿Ya ha acabado la lavadora?». Solo se ejecuta un cambio tras una confirmación. El aviso de fin de ciclo necesita un sensor de estado o potencia.
5. Cuando llegue el equipo, empieza con el [kit estándar de la 1.75C](https://github.com/vicktor/Codol/actions/workflows/amoled175.yml). Guarda la copia de fábrica. Consulta la [guía del firmware](amoled175/) o prepara el [instalador USB para tu servidor](relay/web03/). La actualización OTA usa un paquete firmado por el propietario.

Esta versión es un prototipo por hogar. La vinculación y los planes se gestionan en el servidor propio. El proyecto no proporciona un servicio alojado ni procesa pagos. Faltan pruebas con el hardware, la voz del usuario y las cuentas reales. El reconocimiento entrenado es una preferencia acústica. No concede permisos.

## Funciones de Còdol OS 0.2 que conserva la 1.75C

[![Aplicaciones y escritorios renderizados por el firmware](pruebas/amoled175/OS02.png)](amoled175/#còdol-os-02)

**Desliza hacia arriba para abrir las apps y hacia abajo para ajustar la placa.** Con USB, Pelusa puede escuchar preguntas consecutivas durante 15 s después de responder. Con batería, toca para una sola consulta o pulsa PWR para abrir el menú sin encender el audio.

- [Instalación, gestos y primeras pruebas](amoled175/) · [Kits de firmware](https://github.com/vicktor/Codol/actions/workflows/amoled175.yml)
- [Mi Còdol para Android](android/) · [APK de pruebas](https://github.com/vicktor/Codol/actions/workflows/android.yml)
- [Servidor de voz v2](relay/) para OpenAI o Gemini, dictado y acceso opcional a Empremta. Actualiza el servidor antes que el firmware si usas voz en línea.

Las imágenes se han generado con datos simulados. Falta medir la autonomía, el audio y el rendimiento en la placa física. El [script de las 16 vistas](pruebas/amoled175/os02.sh) usa el código C del dispositivo.

## Probar Còdol hoy

[![Pelusa en ocho estados de la 1.75C](pruebas/amoled175/Pelusa-175.png)](pruebas/amoled175/)

[Ver las pantallas y los resultados de activación en audio continuo](pruebas/amoled175/) · [Guía de la 1.75C](amoled175/)

**Empieza por la Waveshare ESP32-S3-Touch-AMOLED-1.75C**. Instala el [firmware de la placa](amoled175/) y conecta [Mi Còdol para Android en Kotlin](android/). En espera pulsa PWR 1,5 s para ver el tiempo y toca para cambiar de escena. Con USB, PWR 2,5 s abre el enlace Bluetooth. La guía incluye un aviso de prueba que no requiere acceso a tus mensajes.

[![El tiempo y los avisos en el firmware de la 1.75C](pruebas/amoled175/Codol-Android.png)](android/)

| Para qué | Primer paso |
|---|---|
| Instalar el firmware y la app Android | [Kits de la 1.75C](https://github.com/vicktor/Codol/actions/workflows/amoled175.yml) · [APK de pruebas](https://github.com/vicktor/Codol/actions/workflows/android.yml) · [Vinculación y permisos](android/) |
| Prototipo anterior para Apple | [Mi Còdol para iPhone y Mac](prototipo/companion/). Ejecuta `./prototipo/companion/Abrir.command` en el Mac. El tiempo usa datos de Open-Meteo. Los avisos y las respuestas son de demostración. |
| Probar en Mac, sin placa | [Simulador de macOS](prototipo/mac/). Desde la raíz, ejecuta `./prototipo/mac/Abrir.command`. Abre **Simular movimientos** para probar los ocho gestos sin usar el micrófono. También puedes probar tu voz. |
| Probar en la **AMOLED 1.75C** | [Instalador para Mac y guía de la 1.75C](amoled175/). Con batería, levántala e inclínala para ver a Pelusa o toca para hablar. Por USB, Pelusa permanece visible y escucha «Hola Còdol» o «Còdol». Pendiente de validación física. |
| Probar en la BOX | [Waveshare 1.85C-BOX Rev 2.0](prototipo/README.md). Comprueba la versión y usa su firmware específico. [Compara la BOX, la AMOLED 1,75″ y la A2](prototipo/Comparar.html) en una copia local. |
| Revisar la placa propia | [Arquitectura de la A2](A2/ARQUITECTURA.md) y [colocación para JLCPCB](A2/JLCPCB/Codol_A2_JLCPCB_Placement_Review.pdf). |

El simulador comparte con el ESP32 el dibujo y la detección de actividad vocal. Se puede elegir el detector de la 1.75C, los perfiles personales o el modelo neuronal opcional del Mac. El audio se procesa en el Mac de forma predeterminada. El [servidor de IA](relay/README.md) es opcional. El botón **Manos libres…** abre la configuración de voz. Para descargar el proyecto completo, usa el [ZIP de la rama principal](https://github.com/vicktor/Codol/archive/refs/heads/main.zip).

**Prueba rápida de los botones**. En el [simulador del Mac](prototipo/mac/#probar-pwr-y-boot), elige **Simular movimientos** y **Batería**. Pulsa **PWR** para despertar a Pelusa, **BOOT** para simular una pregunta y dos veces **BOOT** para ver el resumen de ejemplo. En esta vista el micrófono permanece apagado. El [firmware de la 1.75C](amoled175/#botones-pwr-y-boot) y el Mac comparten el código que distingue las pulsaciones.

### Conoce a Pelusa

En el simulador pulsa **Conoce a Pelusa** para ver seis conversaciones cortas con gestos. Prueba **Criterio propio**. La primera placa se enciende y alguien quiere encargar cien. ¿Qué diría Pelusa? **Escuchar a Pelusa** reproduce la respuesta escrita con una voz del Mac. **Improvisar en el Mac** pide una respuesta nueva a Apple Intelligence cuando esté disponible. La prueba funciona sin micrófono ni clave de API.

El [carácter de Pelusa](relay/voices.json) se comparte entre el modelo del Mac y el servidor de OpenAI o Gemini. Puedes ajustar el tono y la voz en [Voz y personalidad](prototipo/mac/#voz-y-personalidad).

### Preguntar a Pelusa por voz

En el Mac abre [Con_IA.command](prototipo/mac/Con_IA.command), elige OpenAI, Gemini o, si está disponible, **En este Mac · Apple Intelligence**. Con **Probar voz** puedes escuchar el mismo saludo con distintas voces. Elige un estilo en [Voz y personalidad](prototipo/mac/#voz-y-personalidad), edita el texto si quieres y pulsa **Iniciar manos libres** una vez. Espera el saludo. Di «Hola Còdol», espera a ver **Te escucho** y pregunta. Puedes seguir hablando al terminar cada respuesta. Tras 15 segundos sin hablar, la app olvida el diálogo y vuelve a esperar la frase. **Parar** apaga la escucha.

Con OpenAI o Gemini, las pruebas de voz, el saludo y las preguntas pueden consumir crédito. En manos libres se envían automáticamente la pregunta, la personalidad y hasta tres turnos anteriores. Para consultar el correo o la agenda con [Empremta](relay/#consultar-empremta), elige **Modo manual** y confirma cada envío. [Guía de la prueba en Mac](prototipo/mac/#hablar-con-openai-o-gemini).

En la placa elige la opción **2** del instalador y configura el [servidor HTTPS](relay/). El servidor guarda las claves y limita qué proveedores y fuentes se pueden utilizar. En la 1.75C con Còdol OS 0.2, Empremta requiere USB, móvil enlazado, permisos y confirmación con BOOT. La voz de activación no identifica al hablante.

### Actualizar la AMOLED 1.75C por Wi-Fi

Puedes ensayar el proceso desde [Panel web en el Mac](prototipo/mac/#panel-web-y-actualizaciones-de-prueba) sin placa ni micrófono. En la 1.75C instala el [kit con soporte OTA](amoled175/#panel-web-y-actualizaciones-ota) una vez por USB. Con Pelusa en espera y alimentación USB, mantén **BOOT** tres segundos y suelta. Abre [codol.local](http://codol.local) desde la misma red y escribe el PIN del dispositivo. Puedes ajustar el brillo, el volumen y los gestos o subir una actualización firmada. El servidor solo funciona en este modo durante diez minutos.

### Pelusa v2

![Pelusa saluda, escucha, piensa y habla](firmware/graficos/expresiones.png)

En el [simulador 1.7.1](prototipo/mac/) encontrarás **21 gestos** y **9 bocas** debajo de Pelusa. Elige cualquiera de los dos menús o recorre las 30 opciones con las flechas. Toca a Pelusa para volver al saludo. La [demo de 12 segundos](firmware/graficos/Pelusa.mp4) muestra el ciclo de una conversación.

En la [prueba con sonido](firmware/graficos/Pelusa-voz.mp4), Pelusa mueve la boca al ritmo de una voz sintética local. El simulador y las placas estiman la forma de la boca a partir del audio que reproducen, incluida la respuesta de OpenAI o Gemini. El cálculo local es aproximado y no necesita otra petición al servidor.

Para ensayar mensajes con cada gesto, abre [Pelusa-visor.html](firmware/graficos/pelusa/Pelusa-visor.html) desde la copia local del proyecto. Conserva la estructura de carpetas. Desmarca **Usar texto del gesto** para probar el espacio sin rótulo inferior. **Ver halo fijo** añade el borde de una captura del firmware. La [guía del motor gráfico](firmware/README.md#pelusa-v2) explica los estados y las actualizaciones parciales.

El firmware de la 1.75C, la A2 y la BOX busca **30 fps con voz y 10 fps en las pausas**. El objetivo está pendiente de [medición en placa](firmware/README.md#medir-la-fluidez-en-el-esp32-s3). La [comparación de consumo de la A2](A2/autonomia/HALO.md) evalúa por separado la diferencia respecto a la versión anterior y el objetivo de 72 horas.

### Prueba de activación en el Mac

El simulador arranca en **AMOLED 1.75C · ESP32-S3** con el [detector de la placa](amoled175/main/wake175.c). Pulsa **Escucha continua**, alterna «Hola, Còdol», «Còdol» y otras palabras con un segundo de pausa. En **Historial** puedes indicar qué dijiste para medir los aciertos sin modificar el detector. El micrófono solo se activa cuando empiezas la prueba.

Con **IA Mac** seleccionado, pulsa **Probar frase** y di «Hola, Còdol» o «Còdol». Puedes probar las dos sin tomas de aprendizaje. Para analizar un WAV o M4A, pulsa **Probar nota de voz…**. En **Historial** puedes indicar qué dijiste en cada uno de los doce últimos intentos. El [modelo local opcional](prototipo/mac/#ia-mac) utiliza el codificador de Whisper tiny y un clasificador entrenado con voces sintéticas. La prueba de activación no envía audio.

Para ensayar el comparador de plantillas, elige **Mis tomas · Hola, Còdol** y graba tres veces la frase completa. Si también quieres activar con **Còdol**, selecciónalo y graba solo esa palabra tres veces. Entonces podrás elegir **Ambas** y alternar las dos formas sin cambiar de perfil. Cada perfil conserva sus propias tomas y hasta 16 confirmaciones y 16 descartes.

Pulsa **Probar frase** para hacer un intento o **Escucha continua** para probar durante un minuto. En **Ambas**, pulsa **Indicar qué dije…** tras el intento para confirmar la frase pronunciada o descartar las dos. En escucha continua detén la prueba antes de corregir. **Historial** muestra los últimos 12 resultados y marca con un asterisco los que cambiaron gracias al aprendizaje. Al cerrar la app se vacían ambos perfiles. Consulta [cómo se comprobaron las repeticiones](pruebas/README.md).

## Placa A2

**Revisión para presupuesto y pruebas de banco.** Mantener JP1 y JP2 abiertos. Usar un simulador de batería y una fuente limitada según el [protocolo eléctrico](A2/potencia/BANCO.md). Aún hay que validar el encaje del flex, el cargador y el pack. No conectar la LiPo real ni encargar una serie.

<img src="A2/KiCad/Codol_A2_Frontal.png" width="44%" alt="Cara superior con el ESP32 y los conectores"> <img src="A2/KiCad/Codol_A2_Bauber_2027.png" width="44%" alt="Serigrafía trasera bauber.xyz 2027">

[Visor interactivo de la placa](A2/JLCPCB/Visor_A2.html) · [Esquema](A2/KiCad/Esquema.pdf) · [Plano de montaje](A2/KiCad/Montaje.svg) · [Carcasa y tolerancias](A2/mecanica/MECANICA.md)

Para abrir los HTML, descargar con **Download raw file** y abrir la copia local en el navegador. Las imágenes de KiCad emplean cuerpos simplificados en algunas huellas.

[Para qué sirven las 79 piezas](A2/ARQUITECTURA.md) · [Revisión de colocación para JLCPCB (PDF)](A2/JLCPCB/Codol_A2_JLCPCB_Placement_Review.pdf) · [Comparador del lote de cinco](A2/compras/Presupuesto_Codol_A2.html) · [Histórico](historico/)

## Presupuesto de fabricación

| Archivo | Dónde se usa |
|---|---|
| [Codol_A2_RS274X_Bauber_2027.zip](A2/JLCPCB/Codol_A2_RS274X_Bauber_2027.zip) | Entrada Gerber, sin descomprimir. Incluye seis capas de cobre y el contorno de Ø60 mm |
| [Codol_A2_BOM.csv](A2/JLCPCB/Codol_A2_BOM.csv) | BOM de montaje, 39 códigos de pieza |
| [Codol_A2_CPL.csv](A2/JLCPCB/Codol_A2_CPL.csv) | Posición, cara y giro de las 79 piezas de fábrica |
| [Componentes_A2.csv](A2/compras/Componentes_A2.csv) | Lista de compra completa con enlaces, accesorios y referencias de precio |
| [Calculadora.html](A2/compras/Calculadora.html) | Presupuesto editable, series y costes pendientes |

En el [presupuesto de JLCPCB](https://cart.jlcpcb.com/quote) seleccionar una placa única FR-4 de 60 × 60 mm, 1,6 mm de espesor y seis capas. El archivo de perfil define el círculo. Verificar el apilado JLC06161H-3313 y el tratamiento de vías bajo pad. Activar **PCB Assembly → Standard → Top Side**, cargar BOM y CPL, procesar y revisar asignaciones y colocación. El ZIP del repositorio completo no se usa como Gerber. Leer la [guía de montaje y soldadura](A2/JLCPCB/MONTAJE.md) antes de aceptar cambios.

Después del montaje de fábrica quedan siete soldaduras en la placa para los mazos de alimentación, altavoz y pulsador. Se enchufan pantalla y antena. El panel, el pack, el pulsador, la antena y el altavoz se compran por separado.

## Objetivos y evidencia

| Requisito | Estado |
|---|---|
| Pantalla | EastRising ER-TFT021-1 de 2,1 pulgadas, 480 × 480 y táctil. [40 contactos de J1](A2/pantalla/J1_40_contactos.csv) y [plantilla 1:1](A2/pantalla/J1_plantilla_1a1.pdf). Validar contactos, tensión, secuencia de encendido y paso sobre USB. |
| Carcasa | [64 × 70 × 24 mm](A2/mecanica/Cotas_A2.svg) con transición de esquinas de radio 8 a 4 mm en el frontal. Margen calculado vertical de 0,59 mm. Hace falta maqueta con flex y galga inerte de batería. |
| Alimentación | [Liter 804060 de 2.500 mAh](A2/potencia/POTENCIA.md) como candidata con protección y sonda NTC. Falta resolver por escrito el límite de 4,20 V frente a 4,23 V máximos del cargador, la terminación y la ventana térmica. |
| 72 h | Presupuesto de 29,51 mA de media con 15 % de reserva. Con 60 s de verificación y 60 s de uso por hora, la [simulación](A2/autonomia/LEEME.md) da 76,26 h con 24 mA en espera y 53,84 h con 36 mA. Pendiente de medida. |
| 20–40 € | [Coste orientativo a 100 equipos](A2/compras/README.md) de 35,99 € en material y 37,38 € con montaje estimado. Faltan placa, carcasa, extras y logística. El precio final sigue abierto. |
| USB | [Modelo 2D](A2/usb/USB.md) de 91,13 Ω diferenciales. Confirmar con fábrica y medir en prototipo. |

## Código y gráficos

![Expresiones del firmware](firmware/graficos/expresiones.png)

- [Firmware y compilación](firmware/README.md) en C para ESP-IDF v5.4.2. El modo inicial mantiene desactivados el panel experimental y la red.
- [Activación local](firmware/ACTIVACION.md), [motor gráfico RGB565](firmware/main/face.c) y [generador de imágenes](firmware/host/render.py).
- [Servidor de voz opcional](relay/README.md) en Python. Requiere configuración privada, certificado y proveedor de audio. No hay credenciales en el repositorio.

## Reproducción de las pruebas

Abrir [Codol.kicad_pro](A2/KiCad/Codol.kicad_pro) con KiCad 10. Los informes [ERC](A2/KiCad/ERC.txt) y [DRC](A2/KiCad/DRC.txt) enumeran también las reglas omitidas. Con Python 3, compiladores C y C++17 y KiCad CLI disponibles, ejecutar desde la raíz en una copia limpia.

```sh
sh A2/validar.sh
sh firmware/test.sh
(cd relay && python3 -B -m unittest -v)
python3 -B A2/JLCPCB/exportar.py /tmp/Codol_nuevo_RS274X.zip
```

El exportador requiere una ruta de salida nueva. Si se mueve una pieza, actualizar también posiciones, BOM, CPL, renders, visor y pruebas. Los controles digitales no sustituyen la revisión del fabricante ni las pruebas físicas.
