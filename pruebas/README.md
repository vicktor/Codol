# Reconocimiento de «Hola, Còdol»

Se comparan las implementaciones del simulador [1.0](https://github.com/vicktor/Codol/tree/cb1d6c9a86f9c5006ecf64551485804ff0d1cf16) y [1.1](https://github.com/vicktor/Codol/tree/8cddf708acf665b3552cc185a802d7da2fe96558). Ambas reciben exactamente los mismos bloques de voz. Se utilizan sus propios detectores de inicio y final, la extracción de características y las tres plantillas de cada versión. No interviene ningún servicio en la nube.

## Resultados con cuatro perfiles sintéticos reservados

Para la prueba reproducible se usaron cuatro voces de eSpeak NG en castellano y catalán con tres ejemplos de alta por voz. Cada evaluación positiva emplea otra realización, con ritmos distintos a los del alta. Se variaron el desfase de inicio, nivel de señal, eco y ruido de fondo. En los dos últimos grupos se cuentan activaciones indebidas, por lo que menos es mejor.

| Grupo | 1.0 | 1.1 en automático |
|---|---:|---:|
| Frase objetivo limpia | 40/40 | 40/40 |
| Con ruido | 13/40 | 39/40 |
| Con eco | 27/40 | 36/40 |
| Volumen bajo | 4/40 | 33/40 |
| Total de aciertos | 84/160 | 148/160 |
| Falsas activaciones con frases similares | 6/96 | 6/96 |
| Falsas activaciones con frases distintas | 0/96 | 0/96 |

La versión 1.1 aceptó cinco veces «Hola Coto» y una «Hola cloro». Otros dos lotes sintéticos ensayados durante el desarrollo mostraron más confusiones con palabras próximas. En el primero los aciertos pasaron de 44 a 95 sobre 120 y los falsos positivos de 16 a 18 sobre 171. En el segundo los aciertos pasaron de 38 a 102 sobre 120 y los falsos positivos de 17 a 30 sobre 171. Por eso se mantiene el ajuste estricto. El script de esta carpeta reproduce la prueba de cuatro perfiles de la tabla.

Son resultados de regresión sintética. Las voces generadas y las versiones de una misma frase con ruido añadido están correlacionadas. No se puede deducir de ellos la precisión con una persona, ni el número de falsas activaciones por hora. La prueba de volumen bajo aplica una atenuación digital y no simula toda la acústica de una habitación.

## Cómo repetir la tabla en macOS

Con clang y Python 3 en un clon de Git, desde la raíz, ejecuta el siguiente bloque. Instala las dependencias opcionales en una carpeta temporal. La app y el firmware funcionan sin ellas.

```sh
tmp=$(mktemp -d)
python3 -m venv "$tmp/env"
"$tmp/env/bin/python" -m pip install numpy==2.5.5 espeakng-loader==0.2.4
mkdir "$tmp/antes"
git archive cb1d6c9a86f9c5006ecf64551485804ff0d1cf16 firmware/main prototipo/mac | tar -xf - -C "$tmp/antes"
"$tmp/env/bin/python" pruebas/activacion.py --base "$tmp/antes"
```

Omitir `--base` y la extracción de la versión anterior para evaluar solo el código actual. El generador conserva los sonidos en memoria únicamente durante el ensayo. La versión de eSpeak NG de la prueba es la 1.52.0. El resultado puede variar si cambian los datos de las voces.

## Comprobación práctica

Abre el [simulador del Mac](../prototipo/mac/), graba tres tomas y, sin cambiarlas, haz cinco intentos con tu frase y cinco con frases cercanas. Cuenta por separado los aciertos y las falsas activaciones. Repite con ruido habitual. Si el automático rechaza tu voz, compara con «Más sensible». Si acepta frases vecinas con frecuencia, compara con «Estricta». Anota el modo, el umbral y las dos similitudes. La [descripción de la comparación](../firmware/ACTIVACION.md) explica por qué una sola puntuación puede ser insuficiente.
