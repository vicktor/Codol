# Reconocimiento de Còdol 1.3.0

## IA Mac sin aprendizaje previo

El clasificador opcional distingue «Hola, Còdol», «Còdol» y otras frases. La versión 1.3.0 usa los 2.400 ejemplos de [frases_base.py](frases_base.py) y 2.304 ejemplos adicionales de [variantes.py](variantes.py). Todos son sintéticos y proceden de eSpeak NG. Las variantes modifican la pronunciación, el ritmo, la respuesta acústica y la reverberación. La prueba original conserva sus 480 señales segmentadas. Al ampliar el entrenamiento pueden coincidir variantes de voz entre los lotes. La comparación usa el mismo sintetizador y no mide la generalización a personas.

| 480 ejemplos de examen | Predice Hola, Còdol | Predice Còdol | Predice otra |
|---|---:|---:|---:|
| Hola, Còdol | 119 | 0 | 1 |
| Còdol | 1 | 119 | 0 |
| Otros sonidos del habla | 1 | 1 | 238 |

El ejecutable de la app y el evaluador de Python dieron la misma matriz sin correcciones. Dos frases distintas activaron el detector. Este ensayo cerrado no estima el rendimiento con voz humana, la tasa de falsas alarmas por hora ni el rendimiento de la placa. Los ensayos de otros modos emplean muestras diferentes.

En un lote adicional de desarrollo se compararon ambas versiones sin correcciones. Cada columna de aciertos exige identificar la frase concreta. El último dato cuenta las activaciones indebidas entre 200 frases diferentes de las dos de activación.

| Versión | Hola, Còdol | Còdol | Falsas activaciones |
|---|---:|---:|---:|
| [1.2.9](https://github.com/vicktor/Codol/tree/b23c56497f0d66c98f01d509d224de72ee55e80b) | 68/100 | 60/100 | 2/200 |
| 1.3.0 | 92/100 | 93/100 | 2/200 |

El codificador de Whisper tiny trabaja con 2,4 segundos de contexto y agrupa la parte pronunciada en seis intervalos. La regresión lineal con penalización L2 usa 9.216 valores estandarizados de las cuatro capas de atención. El modelo base está en [Frases.f32](../prototipo/mac/Frases.f32). Las correcciones del usuario ajustan la decisión en memoria en función de su similitud de coseno. Se compara la evolución temporal de los dos últimos bloques en seis intervalos. Se toma el ejemplo más parecido por clase, se reduce su peso si hay otra clase muy próxima y se admite descartar una falsa activación con un parecido menor que el exigido para activar.

### Repetir el examen

En macOS, con las dependencias de voz indicadas al final y la app [compilada con el modelo](../prototipo/mac/#incluir-el-modelo-al-compilar), ejecuta desde la raíz del proyecto. Los archivos temporales se guardan fuera del repositorio. El primer examen evalúa el entrenamiento reproducido. El segundo mide la aplicación instalada directamente sobre las mismas 480 señales.

```sh
work=$(mktemp -d)
app=prototipo/mac/build/1.3.0/Codol.app/Contents
python3 -B pruebas/frases_base.py "$work/train"
python3 -B pruebas/frases_base.py "$work/test" --examen
python3 -B pruebas/variantes.py "$work/extra"
python3 -B pruebas/variantes.py --dev "$work/dev"
python3 -B pruebas/aprender.py "$app/Resources/Encoder.f16" "$work" "$work/Frases.f32"
"$app/MacOS/Codol" --verify-neural "$work/test"
"$app/MacOS/Codol" --verify-neural "$work/dev"
```

### Comparar una nota local

En la app selecciona **IA Mac → Probar nota de voz…** o ejecuta `"$app/MacOS/Codol" --verify-note /ruta/nota.m4a` para evaluar sin correcciones. Cada línea indica el número de muestras a 16 kHz, la clase y las tres puntuaciones. Las clases son 0 para «Hola, Còdol», 1 para «Còdol» y 2 para otras frases.

Para un WAV PCM16 mono a 16 kHz, `python3 -B pruebas/nota_local.py /ruta/nota.wav --labels 1020` compara la secuencia «Còdol», «Hola Còdol», «Codo» y «Hola Còdol». Deja un segundo de silencio entre frases. El script muestra tiempos y niveles y solo exporta segmentos si se indica `--out` con un directorio temporal nuevo. Mantén las grabaciones fuera del repositorio.

## Alternar las dos frases sin cambiar de perfil

Desde la raíz del proyecto con las [dependencias de voz](#repetir-las-pruebas-en-macos), ejecuta `python3 -B pruebas/ambas.py`. El [ensayo](ambas.py) entrena tres tomas de cada frase con ocho voces sintéticas. Cada voz alterna diez pares de intentos nuevos con el mismo micrófono simulado. No interviene el micrófono del usuario. La prueba usa el detector interactivo del Mac, sin corregir antes de medir.

| Entrada en el modo Ambas | Resultado |
|---|---:|
| «Hola, Còdol» reconocido en el perfil largo | 79/80 |
| «Còdol» reconocido en el perfil corto | 75/80 |
| Una frase objetivo se confunde con la otra | 0/160 |
| Falsas activaciones ante frases o palabras parecidas | 29/272 |
| Falsas activaciones ante frases distintas | 0/128 |

Las seis frases restantes se rechazaron. Al final se comprueba por separado que cada una de las 16 exclusiones y reconfirmaciones de control se aplique al perfil correcto. Con ambas frases activadas siguen existiendo confusiones con palabras de sonido cercano. Las condiciones del ensayo son más estables que en la prueba de estrés que sigue. Sus tasas no son directamente comparables.

## Perfiles individuales de las versiones 1.2.7 y 1.2.8

## Qué ocurre después de diez intentos

[repeticiones.py](repeticiones.py) compara el motor de la [1.2.6](https://github.com/vicktor/Codol/tree/df062813a26927b25cc38a363bfe86c4c52e409b) y el actual. Entrena cada frase con tres tomas. En una serie de diez intentos confirma cada rechazo revisable. Luego evalúa diez locuciones nuevas sin ninguna corrección más. Repite el ensayo con las mismas entradas y sin corregir. Por último vuelve a pasar exactamente las señales confirmadas para comprobar si se olvidaron. Este último control se cuenta aparte.

Se usaron ocho voces sintéticas de desarrollo y ocho de reserva con eSpeak NG. Las perturbaciones incluyen cambios de ritmo, pausa, acento, micrófono y distancia simulada. Cada versión procesa el mismo audio con su propio detector de voz y puente de captura.

| Resultado después de las correcciones | 1.2.6 | 1.2.7 |
|---|---:|---:|
| Aciertos nuevos con «Hola, Còdol» | 112/160 | 123/160 |
| Aciertos nuevos con «Còdol» | 77/160 | 107/160 |
| Falsas con frases parecidas a «Hola, Còdol» | 10/288 | 11/288 |
| Falsas con palabras parecidas a «Còdol» | 2/288 | 5/288 |
| Falsas con frases distintas | 0/512 | 0/512 |
| Confirmaciones que volvieron a fallar al repetir el mismo audio | 31/159 | 0/154 |

Cada versión necesitó corregir un número diferente de rechazos. La última fila mide retención. Para predecir el siguiente intento interesa la primera o la segunda fila. Sin corregir, la 1.2.7 obtuvo 90/160 y 54/160 en este ensayo. Con correcciones, solo en las ocho voces de reserva se obtuvieron 64/80 y 53/80. Siguen fallando sobre todo los cambios fuertes de velocidad y distancia. Los falsos positivos con palabras similares aumentaron. Estos resultados no predicen la tasa de aciertos de una persona concreta.

### Repetir la comparación

Con las dependencias de [las pruebas en macOS](#repetir-las-pruebas-en-macos), ejecuta desde la raíz de un clon con historial completo los comandos siguientes. Para probar únicamente la versión actual omite la extracción de Git y los dos argumentos `--base` con sus rutas.

```sh
ref=$(mktemp -d)
git archive df062813a26927b25cc38a363bfe86c4c52e409b firmware/main prototipo/mac | tar -xf - -C "$ref"
python3 -B pruebas/repeticiones.py --base "$ref" --detalle
python3 -B pruebas/repeticiones.py --base "$ref" --reserva --seed 80671 --detalle
```

[FlujoMac.swift](FlujoMac.swift) verifica además 24 entradas estéreo en ocho voces. Cubre voz solo en el canal derecho, canales en oposición de fase y ruido fuerte en el segundo canal. En [test_review.c](../firmware/host/test_review.c) se prueba la retención de 16 positivos y 16 negativos, el apoyo entre dos correcciones, la separación de perfiles, la adaptación del umbral y el borrado. Se ejecuta con `sh firmware/test.sh`.

## Pruebas de voz y animación de Còdol 1.2.6

Los tres ensayos usan voz sintética local, sensibilidad automática y tres tomas por voz. Los aciertos se cuentan antes de aplicar correcciones. Cada fila corresponde a una prueba distinta. Los resultados no estiman el rendimiento de una persona concreta ni las falsas activaciones por hora.

| Ensayo | 1.2.5 | 1.2.6 |
|---|---:|---:|
| Frase objetivo en ocho voces, misma segmentación | 625/672 | 650/672 |
| Falsas con frases parecidas, ocho voces | 38/432 | 25/432 |
| Falsas con frases distintas, ocho voces | 0/384 | 0/384 |
| Frase objetivo con captura y comparación, cuatro voces | 154/160 | 158/160 |
| Falsas con frases parecidas, cuatro voces | 6/96 | 3/96 |
| Falsas con frases distintas, cuatro voces | 0/96 | 0/96 |
| Frase objetivo en escucha continua del Mac | 86/96 | 90/96 |
| Falsas con frases parecidas en escucha continua | 9/48 | 10/48 |
| Falsas con frases distintas en escucha continua | 0/48 | 0/48 |

En escucha continua se separaron las 192 frases en ambas versiones. **Una frase parecida más activó el simulador por error.** En el ensayo independiente de cuatro voces las tres falsas activaciones fueron «Hola Coto». En la prueba adicional de corrección de la 1.2.6, confirmar un rechazo mejoró los aciertos de 138 a 157 de 160 y aumentó las falsas con frases parecidas de 8 a 10 de 144. Las distintas quedaron en 0 de 128.

## Sincronía de Pelusa

[La muestra con sonido](../firmware/graficos/Pelusa-voz.mp4) mezcla frases y vocales aisladas. Los 178 fotogramas usaron las nueve formas de boca. El audio lo genera eSpeak NG en local. La prueba C de vocales artificiales obtuvo 315 aciertos en 315 ventanas de laboratorio. Comprobar si cada boca se corresponde con el habla natural de OpenAI y medir el desfase en el altavoz de la placa requiere una prueba específica.

## Resultados históricos de 1.1 y 1.2

Con ocho voces sintéticas, la versión 1.2 reconoció **625 de 672 intentos** de la frase objetivo (93,0 %), frente a 527 de 672 (78,4 %) en [la versión 1.1](https://github.com/vicktor/Codol/tree/7bab644f9d3aa09dbd9f3684ea1e2dda1599bd0c). Las falsas activaciones con palabras parecidas bajaron de 66 a 38 entre 432 intentos. En otra prueba, el eco provocó dos fallos más que antes.

Ambas versiones usaron sensibilidad automática y tres tomas iniciales por voz. Cada versión generó sus propias plantillas con las mismas muestras de alta. Los resultados se obtuvieron **sin las correcciones manuales del Mac**. Los dos ensayos funcionan localmente con voz sintetizada, sin grabar ni reproducir sonido.

## Ocho perfiles y variaciones de la frase

[validar_voces.py](validar_voces.py) compara los dos motores de reconocimiento con la misma segmentación de voz de la versión actual. El primer lote contiene cuatro perfiles de desarrollo y el segundo, cuatro perfiles de reserva. Cada perfil aporta 84 intentos de la frase objetivo, con 12 por condición. Las tres tomas de alta quedan fuera del recuento.

| Prueba | 1.1 | 1.2 |
|---|---:|---:|
| Frase objetivo, desarrollo | 250/336 | 314/336 |
| Frase objetivo, reserva | 277/336 | 311/336 |
| **Frase objetivo, total** | **527/672** | **625/672** |
| Falsas activaciones con frases parecidas | 66/432 | 38/432 |
| Falsas activaciones con frases distintas | 0/384 | 0/384 |
| Otra voz que pronuncia la misma frase | 8/96 | 11/96 |

La última fila se cuenta aparte. Otra voz puede activar el dispositivo y la comparación acústica no acredita la identidad del hablante.

| Variación en la voz de alta | 1.1 | 1.2 |
|---|---:|---:|
| Tono | 95/96 | 95/96 |
| Ritmo, incluidas velocidades extremas | 82/96 | 81/96 |
| Filtrado y reflexiones para simular otro micrófono | 48/96 | 83/96 |
| Ruido y zumbido | 60/96 | 93/96 |
| Remuestreo del sonido un 5 % en cada dirección | 88/96 | 95/96 |
| Pausa entre palabras | 78/96 | 96/96 |
| Variaciones de acento escrito y entonación | 76/96 | 82/96 |

El remuestreo cambia la frecuencia y la duración a la vez. Las voces y los textos de los dos lotes comparten un sintetizador. El lote de reserva sirve para comparar perfiles adicionales y sigue siendo una prueba sintética.

## Cuatro perfiles con eco y volumen bajo

[activacion.py](activacion.py) compara la cadena completa de cada versión, incluido su propio detector de actividad vocal. Cada una recibe las mismas señales de entrada. Este ensayo emplea otros ritmos, otras frases negativas y otras condiciones acústicas. Sus resultados se presentan por separado.

| Prueba | 1.1 | 1.2 |
|---|---:|---:|
| Frase limpia | 40/40 | 40/40 |
| Ruido | 39/40 | 40/40 |
| Eco | 36/40 | 34/40 |
| Volumen bajo | 33/40 | 40/40 |
| **Frase objetivo, total** | **148/160** | **154/160** |
| Falsas activaciones con frases parecidas | 6/96 | 6/96 |
| Falsas activaciones con frases distintas | 0/96 | 0/96 |

La 1.2 aceptó cuatro veces «Hola Coto», una «Hola cloro» y una «Hola coda». El volumen bajo se simula atenuando la señal. La prueba con eco añade copias retardadas. Para medir distancia y reverberación reales hacen falta el micrófono, la carcasa y la habitación de uso.

## Escucha continua en el Mac, versión 1.2.1

[flujo_mac.py](flujo_mac.py) crea ocho secuencias de 24 frases y tres tomas iniciales por voz. [FlujoMac.swift](FlujoMac.swift) interpola las señales a 48 kHz, duplica el canal y las entrega en bloques de 1024 o 5760 muestras al [conversor y segmentador de la app](../prototipo/mac/Capture.swift). El micrófono permanece apagado. El ensayo usa una carpeta temporal para las señales sintetizadas y la elimina al terminar.

Al subir el nivel de fondo durante la captura, la versión 1.2 encontró 182 segmentos donde había 192 frases. La 1.2.1 estima de nuevo el ruido de la pausa y encontró 24 segmentos en cada secuencia, **192 en total**. En el Mac de desarrollo la comparación automática produjo estos resultados antes de aplicar correcciones.

| Frases en la secuencia | Coincidencias |
|---|---:|
| «Hola, Còdol» a cuatro ritmos, en tres condiciones | 86/96 |
| Frases parecidas | 9/48 |
| Frases distintas | 0/48 |

Las dos últimas filas cuentan activaciones indebidas. El ensayo verifica aparte que, tras corregir, el detector cambie su decisión al repetir la misma señal. Una repetición exacta sirve para verificar la memoria de la corrección. La mejora con una frase nueva se debe medir por separado.

## Efecto de confirmar un rechazo en el Mac, versión 1.2.2

[correccion.py](correccion.py) compara el mismo perfil con y sin una corrección positiva. En cada voz se confirma solo el primer rechazo de una serie de calibración. Hubo un rechazo corregible en siete de las ocho voces. El examen posterior utiliza tomas generadas a otros ritmos. Se simula un cambio de micrófono. Este lote sirvió para ajustar la regla.

| Resultado | Sin corregir | Con corrección |
|---|---:|---:|
| Frase objetivo | 131/160 | 154/160 |
| Falsas activaciones con frases similares | 7/144 | 12/144 |
| Falsas activaciones con frases distintas | 0/128 | 0/128 |

Corregir un rechazo puede aumentar las falsas activaciones. La versión 1.2.2 limita el ajuste automático a la variante confirmada. Si dos frases se confunden, prueba **Era otra frase** tras el falso positivo o el modo **Estricta**. Los grupos de prueba de esta página son distintos y sus resultados no se deben sumar.

## Repetir las pruebas en macOS

Ejecuta estos comandos desde la raíz de un clon Git de Còdol con el historial de la 1.2.5. Necesitas Python 3 y las herramientas de compilación de Apple. El primer comando solo requiere un compilador C11. Los ensayos de voz usan un entorno de Python temporal con NumPy y eSpeak NG 1.52.0. El de escucha continua también usa Swift y AVFoundation.

```sh
sh firmware/test.sh
tmp=$(mktemp -d)
python3 -m venv "$tmp/env"
"$tmp/env/bin/python" -m pip install numpy==2.5.5 espeakng-loader==0.2.4
mkdir "$tmp/antes"
git archive 06244dd733c97dbbe56620bf27d39519b1277830 firmware/main prototipo/mac | tar -xf - -C "$tmp/antes"
"$tmp/env/bin/python" pruebas/validar_voces.py --base "$tmp/antes"
"$tmp/env/bin/python" pruebas/activacion.py --base "$tmp/antes"
"$tmp/env/bin/python" pruebas/flujo_mac.py
"$tmp/env/bin/python" pruebas/correccion.py
```

Para reproducir el ensayo anterior de escucha continua, copia la carpeta `pruebas` a `"$tmp/antes/"` y ejecuta `"$tmp/env/bin/python" "$tmp/antes/pruebas/flujo_mac.py"`. Para regenerar el vídeo instala FFmpeg con libx264 y ejecuta `"$tmp/env/bin/python" pruebas/visemas.py`. El comando sustituye `firmware/graficos/Pelusa-voz.mp4`.

Para evaluar solo el código actual, omite la extracción con Git y el argumento `--base "$tmp/antes"`. Esto también funciona con el ZIP del proyecto. La instalación de las dependencias puede requerir Internet. Los ensayos eliminan los archivos temporales al finalizar. Los resultados pueden variar con otras versiones del sintetizador o de sus voces.

## Comprobar la activación con tu voz

1. Abre el [simulador del Mac](../prototipo/mac/). Graba tres tomas naturales de la misma frase. La versión 1.2 usa **CKWS 2** y necesita nuevas tomas si el perfil se creó con CKWS 1.
2. En «Probar frase», alterna varios intentos de la frase objetivo con palabras parecidas. Anota por separado aciertos y activaciones indebidas, junto con las dos similitudes y el umbral. Repite con el ruido habitual.
3. Para comparar sin sesgo, termina esa serie antes de corregir. En otra serie puedes usar «Sí, era mi frase» tras un rechazo o «Era otra frase» tras una activación indebida. En «Escucha continua», pulsa «Parar escucha» antes de corregir el último intento.
4. Prueba después frases nuevas. Las correcciones son opcionales, solo actúan en la sesión del Mac y desaparecen al borrar el perfil o cerrar la aplicación.

Estos recuentos no predicen la tasa de aciertos de una persona ni las falsas activaciones por hora. La [guía del motor](../firmware/ACTIVACION.md) explica los umbrales, el formato de las plantillas y los controles disponibles en cada plataforma.
