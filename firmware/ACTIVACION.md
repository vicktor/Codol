# Activación local por frase aprendida · 1.2.8

Còdol compara una frase breve con tres ejemplos de la misma voz. La activación funciona sin Internet. El ESP32 y el simulador usan el mismo motor en C. El Mac permite además corregir el último intento durante la sesión.

**Al actualizar desde la 1.1, vuelve a grabar las tres tomas.** Las características acústicas cambiaron y el motor 1.2 rechaza las plantillas CKWS 1. El formato nuevo es **CKWS 2**.

## Entrenar y comprobar el perfil

1. Elige una frase de varias sílabas, como «Hola, Còdol». Graba tres veces la frase completa a un volumen cómodo, con pequeñas variaciones de ritmo. Espera al final del tono de aviso en las placas.
2. Si el alta rechaza una toma, comprueba el ruido, el volumen y que se oigan ambos extremos de la frase. Una toma nueva debe alcanzar una similitud de 0,60 con al menos una anterior. Si la segunda toma es válida pero queda por debajo de 0,60, el motor guarda su plantilla como provisional. Si la siguiente también difiere de la primera y alcanza 0,72 con la provisional, ambas sustituyen la primera y cuentan como dos tomas. Falta una más para completar el perfil. Una provisional no participa en el reconocimiento ni se exporta a NVS.
3. En el [simulador del Mac](../prototipo/mac/), pulsa «Probar frase». Alterna la frase objetivo con palabras parecidas. Anota el resultado, las dos mejores similitudes y el umbral. La puntuación mide semejanza acústica y no equivale a una probabilidad.
4. Si necesitas sustituir el perfil, pulsa «Borrar» en el Mac. En las placas, la pulsación larga de unos siete segundos borra la clave `wake` de NVS y limpia el banco en memoria. Sigue los controles de tu placa para repetir el alta.

### Interpretar un rechazo en el Mac

| Mensaje | Qué ha pasado | Qué comprobar |
|---|---|---|
| Sin voz detectable | La captura no produjo un segmento de voz. | Micrófono de entrada, nivel y ruido ambiente. |
| Duración fuera de rango | El segmento dura menos de 0,30 s o más de 2,00 s. | Pronuncia una sola frase sin pausas largas. |
| Voz muy baja | La amplitud útil fue insuficiente. | Acércate al micrófono. |
| Audio saturado | Más del 1 % de las muestras alcanzó el límite. | Baja la ganancia o aléjate del micrófono. |
| Frase incompleta o Voz poco clara | Hay poca voz útil o el espectro apenas cambia. | Evita golpes al empezar y completa la frase. |
| Tomas diferentes | La toma quedó por debajo del mínimo mostrado. | Si la app conserva la variante, repítela sin borrar el perfil. |
| Sin coincidencia | La mejor similitud quedó por debajo del umbral. | Si dijiste la frase completa, puedes confirmar ese intento. |
| Solo coincide una toma | La mejor superó o igualó el umbral y la segunda quedó corta. | Comprueba si una toma de alta suena muy distinta del resto. |
| Se parece a otra frase | Se parece a un ejemplo descartado durante esta sesión. | Revisa la última decisión si habías pronunciado la frase correcta. |

### Correcciones opcionales del Mac

Con tres tomas y un intento válido, pulsa **«Sí, dije…»** si Còdol la rechazó por error o **«Era otra frase»** si se activó por equivocación. En «Escucha continua», pulsa «Parar escucha» antes de corregir. La escucha dura hasta un minuto. Solo puede corregirse el último intento disponible, una vez. Cambiar de sensibilidad descarta la revisión pendiente.

El simulador mantiene dos perfiles en RAM, «Hola, Còdol» y «Còdol». Cada uno conserva las tres tomas iniciales y hasta 16 ejemplos positivos y 16 negativos. Al llenar un grupo se sustituye su ejemplo más antiguo. Una corrección con una similitud de al menos 0,995 frente a una previa de la misma clase refresca su posición y evita duplicar votos. Si la clase es opuesta, retira el ejemplo contradictorio. Las correcciones se excluyen del bloque CKWS y del firmware de las placas.

El selector cambia de perfil sin mezclar ejemplos. Cambiar de perfil o de sensibilidad descarta la posibilidad de corregir el último intento pendiente. **Borrar** vacía el perfil seleccionado y cerrar la app vacía los dos. **Historial** muestra hasta 12 decisiones por perfil y señala cuándo la decisión fue distinta de la que habría dado el perfil inicial.

### Reconocer las dos frases en el simulador

Tras las tres tomas de cada frase, **Ambas** compara el mismo segmento con los dos perfiles manteniendo sus umbrales independientes. Una coincidencia tiene prioridad sobre un rechazo. Si ambos dan la misma decisión se muestra la mejor similitud, con preferencia por el perfil largo en empate exacto. El historial combinado muestra los valores del perfil elegido. El dispositivo físico conserva el funcionamiento con una sola frase.

**Indicar qué dije…** permite dirigir la confirmación al perfil que corresponde, incluso si los dos fallaron. El otro perfil recibe un ejemplo negativo únicamente si se activó por error. **Ninguna** marca la señal como negativa en ambos. El motor conserva temporalmente la plantilla acústica del último intento válido, sin guardar el PCM. Cada intento admite una sola corrección.

## Cómo se toma la decisión

La captura de activación procesa bloques de 20 ms y espera 600 ms de silencio para cerrar la frase. Si la primera palabra ha durado menos de 400 ms, deja hasta 760 ms para la siguiente. La versión 1.2.6 se adapta con más rapidez a un micrófono silencioso, identifica algunos zumbidos estables y descarta impulsos breves aislados antes de hablar. Si aumenta el ruido durante una frase, el detector busca cinco bloques de nivel bajo y estable respecto al pico de voz. Cuando también se cumple el criterio de cruces por cero o una caída de al menos diez veces en amplitud, actualiza el nivel de fondo al estimar la pausa. La escucha de una consulta usa 360 ms y conserva su umbral original. El detector de actividad vocal de [vad.c](main/vad.c) separa los fragmentos. La comparación de [kws.c](main/kws.c) se aplica una vez por fragmento. El sonido del propio altavoz debe quedar fuera de la captura de activación.

Cada 20 ms se analiza una ventana de 25 ms con preénfasis de 0,65, ventana de Hann, FFT de 512 puntos y 16 bandas mel entre 100 y 7000 Hz. El motor estima el ruido por banda usando hasta ocho ventanas de baja energía. Antes del logaritmo añade 0,03 a la energía de cada banda dividida por el máximo de su trama. Después resta la media de cada banda sobre las tramas activas y normaliza los vectores, que se guardan en enteros de ocho bits.

Se rechazan fragmentos con más del 1 % de muestras prácticamente saturadas, potencia de señal alterna insuficiente, menos de ocho tramas activas o espectro casi estacionario. Antes de comparar se suaviza cada trama con las dos vecinas, asignando peso cuatro a la central y uno a cada vecina. Las plantillas CKWS 2 almacenadas siguen siendo válidas. El alineamiento temporal dinámico (DTW) conserva hasta dos tramas de silencio consecutivas y admite una relación de duraciones entre 0,5 y 2 tras compactar las pausas. Tolera hasta 40 ms de desfase inicial con penalización. La búsqueda se limita a una franja aproximada del 22 % más dos tramas a cada lado. El coste local aumenta en la parte que supera el 40 % de la unidad de distancia y se duplica cuando ambas secuencias llegan a su último 10 %. Así se da más peso a la terminación de frases que empiezan igual.

### Umbrales de la versión 1.2

El ESP32 y el simulador calculan la mediana de las tres similitudes por parejas. Con menos de tres tomas o una mediana inferior a 0,60 conservan el umbral automático de 0,84. Para las demás, calculan el umbral habitual con la mediana menos 0,075, limitada al intervalo 0,740–0,785. Si las propias tomas se parecen poco, el umbral baja hasta la mediana menos 0,035, con suelo de 0,640. Así una mediana de 0,705 produce un umbral base de 0,670. El Mac permite además cambiar el modo.

| Modo con tres tomas | Mejor similitud requerida | Segunda similitud si la mejor es menor de 0,84 |
|---|---:|---:|
| Automático sin correcciones | Umbral calculado | Umbral menos 0,04 |
| Sensible | Menor de 0,72 y el umbral base | Umbral menos 0,08 |
| Estricta | 0,84 | No se requiere |

Con un umbral de 0,785, una mejor puntuación de 0,788 y una segunda de 0,730 producen un rechazo. La segunda debe alcanzar 0,745. Una mejor puntuación de al menos 0,84 basta en cualquiera de los tres modos, salvo que actúe un contraejemplo del Mac.

En el Mac, los positivos se comparan como ejemplos adicionales. En automático, un positivo puede ajustar el umbral solo para una variante parecida. Su límite es su mejor similitud con las tomas originales menos 0,035, con suelo de 0,740. El umbral aplicado nunca sube como consecuencia de una confirmación.

Dos positivos distintos que no superaban 0,740 frente al perfil inicial pueden respaldar una nueva toma si su parecido mutuo alcanza 0,60. El límite local es ese parecido menos 0,03, con suelo de 0,62. La consulta tiene que alcanzar ese límite con uno y quedarse a 0,04 o menos con el otro. Su mejor similitud con el perfil original debe alcanzar la del más débil de los dos, con un margen de 0,05. Se conserva la comprobación de la segunda coincidencia.

En los tres modos un ejemplo negativo puede vetar la decisión si llega al menor valor entre 0,68 y el umbral aplicado menos 0,04, y queda como máximo 0,015 por debajo del mejor positivo o lo supera. Cuando el mejor positivo alcanza 0,995 se exige al negativo al menos la misma puntuación.

## Integración y almacenamiento

La interfaz se declara en [kws.h](main/kws.h). Usa una única tarea o serializa las llamadas. La entrada es PCM mono de 16 kHz con signo y 16 bits. La API cuenta muestras, de 4800 a 32 000, que ocupan hasta 64 000 bytes. El llamante conserva el búfer estable durante el cálculo. Ejecuta el análisis fuera de la interrupción de audio.

| Operación | Resultado |
|---|---|
| `codol_kws_train(pcm, n)` | Añade una toma válida si queda espacio. En caso de rechazo conserva las anteriores. |
| `codol_kws_match(pcm, n, &score)` | Devuelve la decisión. Si se proporciona el puntero, escribe la mejor similitud entre 0 y 1. Sin ejemplos o con señal inválida escribe cero. |
| `codol_kws_runner_up()` y `codol_kws_threshold()` | Consultan la segunda puntuación del último intento y el umbral base. |
| `codol_kws_sensitivity(modo)` | Selecciona `CODOL_AUTO`, `CODOL_SENSITIVE` o `CODOL_STRICT`. |
| `codol_kws_count()` | Cuenta las tomas de alta almacenadas en RAM. |
| `codol_kws_consistency()` | Mediana de las tres similitudes entre tomas, o −1 con el perfil incompleto. |
| `codol_kws_select_profile(0 o 1)` y `codol_kws_clear_all()` | En el Mac, seleccionar un perfil o vaciar los dos. |
| `codol_kws_both_ready()`, `codol_kws_match_both()` y `codol_kws_correct_both()` | En el Mac, consultar si ambos perfiles están completos, comparar y corregir con 0 para la frase larga, 1 para la corta o −1 para ninguna. |
| `codol_kws_corrections(bool)` y `codol_kws_review_used()` | En el Mac, consultar cuántas correcciones siguen activas por clase y si cambiaron la decisión. |
| `codol_kws_clear()` | Vacía plantillas, correcciones y espacio de trabajo en RAM. El llamante gestiona el borrado en NVS. |
| `codol_kws_export(NULL, 0)` | Devuelve el tamaño exacto del perfil, entre 12 y 4767 bytes. |
| `codol_kws_export(dst, cap)` | Devuelve los bytes escritos. Si falta espacio devuelve cero y deja intacto el destino. |
| `codol_kws_import(src, len)` | Comprueba versión, longitud, tomas, tramas, vectores y CRC-32 antes de reemplazar el perfil. Si falla conserva el banco anterior. |

La cabecera empieza con los cuatro bytes `CKWS` y el byte de versión `2`. Cada toma incluye hasta 99 tramas de 16 bytes. El CRC-32 detecta daños accidentales. Trata el perfil como información privada derivada de la voz. Al guardar en NVS, verifica la escritura y la recuperación tras reiniciar. Una importación fallida no borra el perfil antiguo del almacenamiento.

La opción de compilación `CODOL_KWS_INTERACTIVE` añade en el Mac las funciones `codol_kws_can_review()`, `codol_kws_correct(bool intended)`, `codol_kws_discard_review()`, `codol_kws_comparison_threshold()` para el umbral aplicado al último intento y `codol_kws_excluded()`. El motor utiliza memoria estática. El PCM y la copia persistente se reservan aparte. En el ESP32 conviene medir el tiempo de proceso con dos segundos de voz, los desbordamientos de audio y la memoria disponible durante la captura.

## Verificación

Desde la raíz del proyecto, ejecuta `sh firmware/test.sh`. El ensayo local C11 comprueba la segmentación, el reconocimiento y el dibujo de siete superficies. En [test_kws.c](host/test_kws.c) se comprueban además los dos límites de duración, el cuarto intento de alta, el perfil lleno y la conservación del banco al rechazar datos truncados o corruptos.

| Señal de prueba | Similitud en 1.2 | Decisión |
|---|---:|---|
| Patrón original | 1,0000 | Aceptado |
| Volumen menor y silencios añadidos | 0,9950 | Aceptado |
| Ritmo lento y ruido | 0,9897 | Aceptado |
| Ritmo rápido y tono diferente | 0,9818 | Aceptado |
| Resonancias en orden inverso | 0,4259 | Rechazado |
| Otras resonancias, ruido blanco, tono constante o silencio | 0,0000 | Rechazado |
| Patrón tras restaurar las tres tomas | 0,9906 | Aceptado |

En el [ensayo reproducible de ocho voces sintéticas](../pruebas/README.md), la versión 1.2 reconoció 625 de 672 intentos y se activó con 38 de 432 frases parecidas. En el otro banco reconoció 154 de 160 intentos, incluidos 34 de 40 con eco. Los ensayos se ejecutaron sin correcciones del Mac.

Para comparar archivos PCM propios ya segmentados, el ejecutable de prueba acepta tres ficheros de alta seguidos de uno o más ficheros de consulta. Deben ser PCM16LE mono a 16 kHz sin cabecera WAV.

```sh
tmp=$(mktemp -d)
cc -std=c11 -O2 -Wall -Wextra -Werror -pedantic firmware/main/kws.c firmware/host/test_kws.c -lm -o "$tmp/kws"
"$tmp/kws" alta1.pcm alta2.pcm alta3.pcm prueba-positiva.pcm prueba-negativa.pcm
```

Queda por medir el comportamiento con voces reales, el micrófono de cada placa y la carcasa definitiva. Cuenta por separado los fallos de captura, los rechazos de frases válidas y las activaciones por hora de conversación o ruido ambiente. Reserva otras sesiones para comprobar los ajustes. Una grabación reproducida por otro altavoz puede activar el equipo. La comparación por voz no sirve para autenticar a una persona.
