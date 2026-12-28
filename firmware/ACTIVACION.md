# Activación local por frase aprendida

El dispositivo compara un fragmento de voz con hasta tres ejemplos de una misma frase. La comparación funciona sin red, sin modelo descargable y sin servicios externos. La señal de actividad del micrófono solo indica que conviene escuchar. El código que gestiona el micrófono debe capturar una frase completa, separar los silencios y entregarla a [kws.c](main/kws.c). Si se pierde el comienzo al despertar el microcontrolador, registrar ese fallo antes de ajustar el umbral.

**Estado de la prueba.** El motor se ha compilado y probado como C11 en el ordenador con señales sintéticas. Queda por medir la activación con voces reales, el T5848, el montaje acústico final y el firmware cargado en el ESP32-S3. Una grabación reproducida por otro altavoz puede activar el equipo. La coincidencia acústica no identifica de forma segura al hablante.

## Alta y uso

1. Elegir una frase breve de varias sílabas, por ejemplo «Hola, Còdol». Capturar tres tomas separadas con ligera variación normal de ritmo y distancia. Evitar que suene el altavoz del equipo durante el alta.
2. Pasar una toma cada vez, ya segmentada, en PCM mono de 16 kHz, entero con signo de 16 bits. Se admiten **4800–32 000 muestras**, de 0,30 a 2,00 s. La API recibe cantidades de muestras. El búfer de dos segundos ocupa 64 000 bytes. El llamante conserva su propiedad.
3. Guardar las tomas aceptadas. Si se rechaza una, repetirla con una locución clara y comprobar que la señal no se ha recortado al principio o al final. El módulo permite registrar ejemplos distintos, así que el alta debe guiar al usuario para repetir siempre la misma frase.
4. Durante la escucha, comparar cada frase una sola vez. Evitar que el propio audio de respuesta vuelva a activar la detección. Registrar duración, puntuación y decisión durante las pruebas, sin conservar grabaciones de voz por defecto.
5. Para sustituir o borrar la frase, limpiar tanto la memoria del módulo como su copia persistente. Las plantillas contienen información derivada de la voz. Tratarla como dato privado.

## Integración

Las declaraciones están en [kws.h](main/kws.h). Usar una única tarea o serializar todas las llamadas. Los datos de entrada deben permanecer estables hasta que termine cada función. No hacer el cálculo en una interrupción de audio.

| Operación | Resultado |
|---|---|
| `codol_kws_train(pcm, n)` | Añade una toma válida. Devuelve falso si el audio no cumple los controles o ya hay tres ejemplos. Conserva los anteriores. |
| `codol_kws_match(pcm, n, &score)` | Compara con todos los ejemplos y utiliza la mejor similitud entre 0 y 1. El puntero de puntuación puede ser nulo. Sin ejemplos o con señal inválida devuelve falso y puntuación cero. |
| `codol_kws_count()` | Número de tomas almacenadas en RAM. |
| `codol_kws_clear()` | Vacía las plantillas y el espacio de trabajo en RAM. No modifica NVS. |
| `codol_kws_export(NULL, 0)` | Devuelve el tamaño exacto. El formato ocupa entre 12 y 4767 bytes. |
| `codol_kws_export(dst, cap)` | Escribe el bloque completo y devuelve los bytes usados. Devuelve cero si no cabe y deja el destino intacto. |
| `codol_kws_import(src, len)` | Valida versión, longitud, número de tomas, tramas, vectores y CRC-32 antes de reemplazar el banco. Un rechazo mantiene el contenido anterior. |

El bloque persistente empieza por CKWS, versión 1. Guarda hasta 99 tramas de 16 bytes por toma. El CRC permite detectar daños accidentales. El llamante gestiona el almacenamiento NVS, la política de borrado y el control de acceso. Al leer, comprobar el tamaño antes de reservar memoria y verificar el resultado de la importación. Tras guardar, comprobar la escritura persistente y recuperar la copia en un reinicio de prueba. Si cambian las características espectrales o la codificación, cambiar la versión del formato y repetir el alta.

El motor utiliza buffers estáticos. En la compilación local optimizada el objeto ocupó unos 16,6 kB de datos, además del código y la pila. El PCM y el bloque de persistencia son externos. Evitar reservas grandes en la pila de la tarea. Medir en destino el tiempo de proceso al comparar dos segundos con tres tomas, la memoria libre, los desbordamientos de audio y la energía por activación.

## Qué calcula

Cada 20 ms se analiza una ventana de 25 ms con preénfasis, ventana de Hann, FFT de 512 puntos y 16 bandas mel entre 100 y 7000 Hz. El modelo comprime las energías en escala logarítmica y normaliza cada trama. Se resta el 60 % del perfil medio de la frase para atenuar la coloración común del canal. Se cuantizan las bandas en enteros de ocho bits.

Se rechazan fragmentos con más del 1 % de muestras prácticamente saturadas, potencia de señal alterna insuficiente, menos de ocho tramas activas o espectro casi estacionario. Estos controles filtran casos sencillos. Hace falta detección de actividad vocal antes de invocar el motor.

El alineamiento temporal dinámico, DTW, permite variaciones de ritmo. Se limita la diferencia de duración a una proporción entre 0,60 y 1,67 y la búsqueda a una franja aproximada del 18 % más dos tramas. La puntuación mide semejanza y carece de interpretación probabilística. El límite estricto es 0,84. Con tres tomas, el modo automático calcula la mediana de las tres similitudes por parejas y le resta 0,075, con límites 0,74 y 0,84. Para un intento por debajo de 0,84 se requiere también que la segunda mejor coincidencia llegue al umbral menos 0,08. Al entrenar se rechaza una nueva muestra si su parecido con todas las anteriores es inferior a 0,60. El simulador permite probar también 0,72 y 0,84. El ESP32 conserva la calibración automática.

Desde la versión 1.1, la captura de activación espera 600 ms de pausa, rechaza impulsos breves y conserva un máximo de dos tramas de silencio consecutivas durante la comparación. La escucha de consultas conserva el cierre a 360 ms. El filtro estima el fondo por banda en hasta ocho ventanas de baja energía. El formato CKWS y su tamaño siguen siendo compatibles. Conviene repetir el alta al cambiar de micrófono o de versión del detector.

## Prueba reproducible

Desde el directorio de firmware, con [test_kws.c](host/test_kws.c) y un compilador C11 con biblioteca matemática.

```sh
cc -std=c11 -O2 -Wall -Wextra -Werror -pedantic main/kws.c host/test_kws.c -lm -o /tmp/codol-test-kws
/tmp/codol-test-kws
```

El ensayo sintético pasó también con los sanitizadores de memoria y comportamiento indefinido de Clang. Resultados de referencia en el ordenador de desarrollo, redondeados a cuatro decimales.

| Señal sintética | Similitud | Resultado |
|---|---:|---|
| Patrón original | 1,0000 | Aceptado |
| Volumen menor y silencios añadidos | 0,9937 | Aceptado |
| Ritmo lento y ruido | 0,9854 | Aceptado |
| Ritmo rápido y tono diferente | 0,9819 | Aceptado |
| Secuencia de resonancias en orden inverso | 0,7465 | Rechazado |
| Otras resonancias, ruido blanco, tono constante o silencio | 0,0000 | Rechazado |
| Patrón tras restaurar las tres tomas | 0,9860 | Aceptado |

También se prueban los dos límites de duración, un cuarto intento de alta, restauración de la capacidad máxima, bloque truncado, datos corruptos, estructuras inválidas aun con CRC correcto y conservación del banco tras error.

Para contrastar grabaciones propias de forma local, el mismo ejecutable acepta tres ficheros de alta seguidos de uno o más ficheros de prueba. Deben ser PCM crudo de 16 bits con signo en orden little-endian, mono a 16 kHz y sin cabecera WAV.

```sh
/tmp/codol-test-kws alta1.pcm alta2.pcm alta3.pcm prueba-positiva.pcm prueba-negativa.pcm
```

Para validar el producto, separar personas, sesiones, distancias y ruido de fondo. Medir el porcentaje de frases válidas que se pierden y las falsas activaciones por hora de ambiente, conversación y reproducción propia. Incluir palabras fonéticamente semejantes y fallos de inicio de captura. Ajustar el umbral con una parte de esas grabaciones y reservar otras intactas para la evaluación final. Los resultados sintéticos de esta página no estiman esas tasas.
