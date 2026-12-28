# Reconocimiento de «Hola, Còdol» en la versión 1.2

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

Ejecuta estos comandos desde la raíz de un clon Git de Còdol con la versión 1.2 y el historial de la 1.1. Necesitas Python 3 y las herramientas de compilación de Apple. El primer comando solo requiere un compilador C11. Los ensayos de voz usan un entorno de Python temporal con NumPy y eSpeak NG 1.52.0. El de escucha continua también usa Swift y AVFoundation.

```sh
sh firmware/test.sh
tmp=$(mktemp -d)
python3 -m venv "$tmp/env"
"$tmp/env/bin/python" -m pip install numpy==2.5.5 espeakng-loader==0.2.4
mkdir "$tmp/antes"
git archive 7bab644f9d3aa09dbd9f3684ea1e2dda1599bd0c firmware/main prototipo/mac | tar -xf - -C "$tmp/antes"
"$tmp/env/bin/python" pruebas/validar_voces.py --base "$tmp/antes"
"$tmp/env/bin/python" pruebas/activacion.py --base "$tmp/antes"
"$tmp/env/bin/python" pruebas/flujo_mac.py
"$tmp/env/bin/python" pruebas/correccion.py
```

Para evaluar solo el código actual, omite la extracción con Git y el argumento `--base "$tmp/antes"`. Esto también funciona con el ZIP del proyecto. La instalación de las dependencias puede requerir Internet. Los ensayos eliminan los archivos temporales al finalizar. Los resultados pueden variar con otras versiones del sintetizador o de sus voces.

## Comprobar la activación con tu voz

1. Abre el [simulador del Mac](../prototipo/mac/). Graba tres tomas naturales de la misma frase. La versión 1.2 usa **CKWS 2** y necesita nuevas tomas si el perfil se creó con CKWS 1.
2. En «Probar frase», alterna varios intentos de la frase objetivo con palabras parecidas. Anota por separado aciertos y activaciones indebidas, junto con las dos similitudes y el umbral. Repite con el ruido habitual.
3. Para comparar sin sesgo, termina esa serie antes de corregir. En otra serie puedes usar «Sí, era mi frase» tras un rechazo o «Era otra frase» tras una activación indebida. En «Escucha continua», pulsa «Parar escucha» antes de corregir el último intento.
4. Prueba después frases nuevas. Las correcciones son opcionales, solo actúan en la sesión del Mac y desaparecen al borrar el perfil o cerrar la aplicación.

Estos recuentos no predicen la tasa de aciertos de una persona ni las falsas activaciones por hora. La [guía del motor](../firmware/ACTIVACION.md) explica los umbrales, el formato de las plantillas y los controles disponibles en cada plataforma.
