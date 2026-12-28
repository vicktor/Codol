# Còdol en el Mac

Prueba la cara, graba una frase y entrena la activación sin una placa. La app empieza con el micrófono apagado. Funciona en local sin cuenta ni conexión.

## Abrir

Si recibiste **Codol.app**, ábrela con doble clic. Si tienes el código fuente, conserva la carpeta `firmware` al lado de `prototipo` y abre **Abrir.command**. También puedes ejecutar desde la raíz del proyecto lo siguiente.

```sh
./prototipo/mac/Abrir.command
```

Para compilar hacen falta macOS 13 o posterior y las herramientas de línea de comandos de Xcode con Swift. Si faltan, se instalan con `xcode-select --install`. El script compila para la arquitectura del Mac y deja una app con firma local en `prototipo/mac/build/1.1/Codol.app`. No requiere paquetes adicionales. Una copia compilada en Apple Silicon necesita un Mac compatible. La firma local carece de notarización de Apple.

## Sensibilidad en la versión 1.1

Tras las tres tomas se habilita el selector. **Automática** usa la similitud entre las muestras para calcular un umbral entre 0,74 y 0,84. **Más sensible** baja el umbral a 0,72 para ensayar condiciones difíciles. **Estricta** recupera 0,84. Si la mejor coincidencia está por debajo de 0,84, otra toma también debe acercarse al límite. Cambiar el modo conserva el perfil y reinicia el contador. Una puntuación de 0,788 es una similitud, no un porcentaje de certeza.

Haz cinco pruebas diciendo tu frase y anota cuántas la activan. Después, prueba cinco frases similares que deberían ignorarse. El contador acumula las coincidencias de todas las pruebas, incluidas las negativas. Cambia de modo y vuelve al anterior si quieres ponerlo a cero. Si se confunde con palabras habituales, usa una frase más distintiva. La expresión se actualiza durante toda la toma. El detector espera 600 ms de silencio antes de darla por terminada.

## Primera prueba

1. **Toca la cara** para pasar por las siete expresiones. En **Simulaciones** puedes elegir cualquiera de ellas o mostrar nueve errores. Siempre aparece un aviso de simulación. Estos controles mantienen el micrófono apagado.
2. Pulsa **Probar audio** para escuchar tres notas locales. La boca se anima con el volumen de reproducción.
3. Pulsa **Grabar mi voz** y concede el permiso de macOS si quieres probar el micrófono. Di una frase y pulsa **Detener**. Al llegar a ocho segundos la captura termina sola. Oirás tu propia voz. **Reproducir** repite la última frase y **Borrar** la descarta.
4. En **Frase de activación**, pulsa **Grabar toma 1** y di «Hola, Còdol». Haz una pausa hasta que se cierre la toma. Repite con las tomas 2 y 3. Busca una duración de entre 0,3 y 2 segundos por frase. El límite de espera de cada toma es de cinco segundos.
5. Pulsa **Probar frase** y repítela. Prueba después otra frase. Verás la similitud y el umbral del firmware. El botón **Borrar** de esta sección elimina el perfil de activación. La coincidencia acústica no identifica con seguridad al hablante.

Solo se captura audio al pulsar un control de grabación o de prueba de frase. El indicador superior cambia mientras el micrófono está activo. Si deniegas el permiso, puedes revisarlo en Ajustes del Sistema → Privacidad y seguridad → Micrófono. Las simulaciones y la prueba de sonido siguen disponibles.

La última frase grabada y el perfil de tres tomas son independientes. Se conservan en memoria hasta borrarlos o cerrar la app. Las tomas de activación nunca se envían al servidor. Al cerrar la ventana se termina la aplicación.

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
- El audio se convierte en memoria a PCM mono de 16 bits a 16 kHz. El entrenamiento y la comparación usan [vad.c](../../firmware/main/vad.c) y [kws.c](../../firmware/main/kws.c). La captura de activación se inicia a mano y analiza una sola frase. No hay escucha continua.
- La interfaz reproduce estados de producto y permite ensayar fallos. Las pruebas de sonido del Mac no miden el micrófono, altavoz, latencia, calor ni autonomía del equipo físico.

## Verificación

Desde la raíz del proyecto, el primer comando genera el paquete sin abrirlo. El segundo recompila y ejecuta pruebas con señales sintéticas sin abrir ventanas, activar el micrófono, reproducir sonido ni usar la red.

```sh
./prototipo/mac/Abrir.command --build
./prototipo/mac/Abrir.command --test
```

Si hay voces instaladas en macOS, `python3 prototipo/mac/voces.py` ejecuta también un ensayo con voces sintéticas. Genera las muestras en una carpeta temporal sin reproducir sonido.

Se comprueban las siete expresiones, el parpadeo, la conversión PCM, el límite de ocho segundos, el formato WAV, el detector de actividad, el alta de tres muestras, la similitud, el borrado y la validación del intercambio con el servidor. La prueba interactiva de voz real requiere el permiso del usuario.
