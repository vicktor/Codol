# Còdol en el Mac

Conoce a Pelusa v2, la mascota de Còdol. Graba una frase y entrena la activación sin una placa. La app empieza con el micrófono apagado. Funciona en local sin cuenta ni conexión.

## Abrir

Si recibiste **Codol.app**, ábrela con doble clic. Si tienes el código fuente, conserva la carpeta `firmware` al lado de `prototipo` y abre **Abrir.command**. También puedes ejecutar desde la raíz del proyecto lo siguiente.

```sh
./prototipo/mac/Abrir.command
```

Para compilar hacen falta macOS 13 o posterior y las herramientas de línea de comandos de Xcode con Swift. Si faltan, se instalan con `xcode-select --install`. El script compila para la arquitectura del Mac y deja una app con firma local en `prototipo/mac/build/1.2.6/Codol.app`. No requiere paquetes adicionales. Una copia compilada en Apple Silicon necesita un Mac compatible. La firma local carece de notarización de Apple.

## Probar «Hola, Còdol» en la versión 1.2.6

1. Comprueba que la esquina inferior indica **SIMULADOR MAC 1.2.6**. El perfil se conserva en memoria durante una sesión. Cada sesión requiere tres tomas.
2. Pulsa **Grabar toma 1**, espera a que se indique que el micrófono está activo y di «Hola, Còdol» a tu ritmo habitual. Deja una pausa. Repite con las dos tomas restantes, variando un poco el ritmo de forma natural. Se admite una frase de 0,3 a 2 segundos y se espera hasta cinco segundos por toma.
   Si aparece **Tomas diferentes** y se ha guardado una variante, repite la frase con el mismo ritmo sin borrar el perfil. Si las dos últimas tomas coinciden entre sí y difieren de la primera, verás **Dos tomas coinciden**. En ese caso solo falta una toma válida. Si ves **Voz muy baja**, **Audio saturado** o **Frase incompleta**, corrige la causa indicada antes de volver a grabar.
3. Pulsa **Probar frase** y repítela una vez. En cada intento verás la mejor similitud, la segunda y el umbral. Una coincidencia indica que las características acústicas se parecen a las de tus tomas. La puntuación carece de valor como probabilidad o identificación del hablante.
4. Si el simulador rechaza una frase correcta, pulsa **Sí, era mi frase**. Para una activación equivocada, pulsa **Era otra frase**. Cada corrección utiliza el último intento válido una sola vez. No se repite la grabación. Si faltó voz, se recortó la señal o la duración quedó fuera de rango, vuelve a probar. El contador conserva las decisiones originales.
5. Con **Escucha continua** puedes probar varias veces durante un minuto sin volver a pulsar el botón. Deja aproximadamente un segundo de silencio entre frases. El simulador vuelve a escuchar tras cada resultado. Pulsa **Parar escucha** para salir antes de tiempo o corregir el último intento. Esta función solo comprueba la activación y nunca inicia una consulta de IA.

**Perfil local.** La app mantiene las tres tomas como plantillas espectrales. Durante la sesión puede conservar además cuatro ejemplos positivos y cuatro negativos. El micrófono de activación se cierra al terminar la prueba y las muestras de audio se descartan. Si quieres empezar de cero, pulsa **Borrar** en la sección de la frase. Al cerrar la ventana se borra el perfil entero, incluidas las correcciones. El firmware usa el mismo motor base con tres tomas. Las correcciones del simulador son una herramienta local y no se copian al ESP32.

**Sensibilidad.** En automático se calcula el umbral con las tres tomas, normalmente entre 0,740 y 0,785. Una corrección positiva puede reducirlo hasta 0,740 solo al oír una variante parecida a la que has confirmado. Verás el umbral base en el panel y el aplicado a cada intento bajo la cara. El selector permite fijar 0,720 o usar el ajuste estricto de 0,840. Un resultado inferior a 0,840 también requiere el respaldo de una segunda muestra. Cambiar de modo conserva el perfil y reinicia el contador. Compara la misma frase y otras muy parecidas antes y después de corregir. Consulta las [pruebas reproducibles](../../pruebas/README.md) y las [reglas de decisión](../../firmware/ACTIVACION.md).

## Pantalla y sonido

![Expresiones de Pelusa](../../firmware/graficos/expresiones.png)

- **Ver demo sin micrófono** muestra cómo Pelusa saluda al despertar, escucha, piensa, responde y se duerme. Son doce segundos de animación con volumen simulado, sin grabaciones, sonido ni red. Puedes salir en cualquier momento.
- **Elegir expresión** permite repetir el saludo, ver a Pelusa dormida en el Mac o mantenerla hablando con volumen simulado en **Voz**. Toca a Pelusa para recorrer las siete expresiones. **Simular error** permite probar nueve casos de fallo.
- **21 gestos** y **9 bocas** aparecen debajo de los controles de audio. Elige un gesto para verlo en bucle o una boca para verla fija. Las dos flechas recorren las 30 opciones y el contador indica cuál estás viendo. Toca a Pelusa para salir. El clic derecho sobre ella conserva la galería agrupada por temas. Estos controles quedan desactivados durante la demo, la grabación, la consulta y la reproducción.
- **Probar audio** reproduce tres notas locales. Para probar la sincronía habla con **Grabar mi voz** o mira [Pelusa con sonido](../../firmware/graficos/Pelusa-voz.mp4). Durante la reproducción de tu voz o de la respuesta de IA, la app analiza 50 ms de audio alrededor de la posición del reproductor. El halo cálido sigue el volumen de salida y el azul sigue la entrada.
- **Grabar mi voz** permite grabar hasta ocho segundos, de forma independiente al perfil. Pulsa **Detener** para reproducir antes. **Reproducir** repite la última frase y el botón **Borrar** situado debajo de la cara la descarta. Solo esa grabación se puede enviar a la IA tras confirmarlo.
- El indicador superior muestra el estado del micrófono. Si deniegas el permiso, puedes revisarlo en Ajustes del Sistema → Privacidad y seguridad → Micrófono.

| Menú | Animaciones de Pelusa |
|---|---|
| Conversación | Saludar, activar, escuchar, preguntar, pensar, contestar y hablar |
| Emociones | Duda, preocuparse, enfadarse y abrazo |
| Celebraciones | Éxito, cumpleaños, felicitar y regalo |
| Tareas | Calendario, correo y buscar |
| Descanso | Parpadear, respirar y dormir |

Las opciones de **Tareas** muestran únicamente gestos. **Conversación → Hablar** recorre las nueve formas de la boca en una secuencia de ejemplo. El audio real activa las nueve formas según el sonido. El [analizador](../../firmware/main/viseme.c) reconoce indicios de cierre, apertura, cinco vocales y fricción labial. Puede confundir sonidos rápidos o superpuestos. No transcribe lo que dices ni utiliza una llamada adicional a la IA.

## Respuesta de IA opcional

**Inicio en un solo paso.** Guarda lo que necesites antes de cerrar la sesión local, ya que el perfil y la última frase se borran al salir. Abre [Con_IA.command](Con_IA.command) con doble clic. Requiere Python 3.11 o posterior. La terminal pide la clave de API de OpenAI de forma oculta. No se guarda en el proyecto ni se pasa a la app. Se crea un token nuevo para esa sesión y se arranca el servidor en el mismo Mac. Si ya hay otro servidor en el puerto 8787, usa otro puerto con `CODOL_PORT=8788 ./prototipo/mac/Con_IA.command` desde la raíz.

En Còdol, pulsa **Grabar mi voz**, habla, detén la grabación y elige **Enviar a la IA…**. Confirma la consulta si quieres enviarla. El audio del aprendizaje se procesa siempre en local. Cuando cierres esta segunda aplicación también se detendrá su servidor. Las consultas son independientes y pueden consumir crédito de API.

### Configuración manual

Para usar la IA con un servidor gestionado por separado hace falta arrancar en este mismo Mac el [servidor de voz](../../relay/README.md) con su configuración privada. El servidor gestiona la clave de OpenAI. La app solo necesita el token que comparte con ese servidor. Cierra la app y, desde la raíz del proyecto en otra terminal, inicia una sesión con ese token.

```sh
export CODOL_TOKEN="$(python3 -c 'from getpass import getpass; print(getpass("Token local de Còdol > "))')"
./prototipo/mac/Abrir.command
unset CODOL_TOKEN
```

El destino está limitado a `127.0.0.1`, puerto 8787. Si el servidor usa otro puerto, define también `CODOL_PORT` en la misma terminal. El token se pasa en memoria al proceso. El script excluye la clave del proveedor de la compilación y del arranque.

Tras grabar una frase elige **Enviar a la IA…**. Cada envío exige una confirmación específica. El servidor local remite la grabación a OpenAI y la solicitud puede consumir crédito. La respuesta se identifica como voz generada por IA. Cancelar la espera interrumpe la recepción, aunque la consulta podría haberse enviado ya. Con el servidor desactivado se mantiene la reproducción local.

## Qué se prueba

- La imagen de 480 × 480 usa [face.c](../../firmware/main/face.c) a través de un puente C. Convierte el mismo RGB565 a color de pantalla del Mac.
- El audio se convierte en memoria a PCM mono de 16 bits a 16 kHz. El entrenamiento y la comparación usan [vad.c](../../firmware/main/vad.c) y [kws.c](../../firmware/main/kws.c). El modo continuo procesa las tramas que van llegando y conserva como máximo el segmento en curso y un fragmento de trama.
- La interfaz reproduce estados de producto y permite ensayar fallos. Las pruebas de sonido del Mac no miden el micrófono, altavoz, latencia, calor ni autonomía del equipo físico.

## Verificación

Desde la raíz del proyecto, el primer comando genera el paquete sin abrirlo. El segundo recompila y ejecuta pruebas con señales sintéticas sin abrir ventanas, activar el micrófono, reproducir sonido ni usar la red.

```sh
./prototipo/mac/Abrir.command --build
./prototipo/mac/Abrir.command --test
```

Si hay voces instaladas en macOS, `python3 prototipo/mac/voces.py` ejecuta también un ensayo con voces sintéticas. Genera las muestras en una carpeta temporal sin reproducir sonido.

Se comprueban las siete expresiones, los 21 gestos, las nueve bocas, las etapas y el volumen de la demo, la conversión PCM, el límite de ocho segundos, el formato WAV, el detector de actividad, el alta de tres muestras, la separación de dos frases, las correcciones positivas y negativas, el borrado y la validación del intercambio con el servidor. La prueba interactiva de voz real requiere el permiso del usuario.
