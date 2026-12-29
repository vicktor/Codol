# Carga del halo en la A2

Queda pendiente medir la placa. Con el perfil previsto de 60 s de interacción por hora, cada 1 mA adicional durante toda la interacción suma 1,2 mAh en 72 h. En cambio, 1 mA adicional permanente suma 72 mAh. Con 2.500 mAh nominales y un 85 % útil supuesto, el presupuesto total es de 2.125 mAh, unos 29,514 mA de media.

Para evaluar la versión con Pelusa v2, anota la revisión exacta de cada prueba. La comparación con la 1.2.4 incluye el coste de la mascota y el cambio de cadencia. Para aislar la mascota, conserva la cadencia adaptativa en ambos ensayos y compara por separado con la [revisión previa a Pelusa](https://github.com/vicktor/Codol/tree/24c30d583ecbe7cfedfda47c485f873b39ac399d). El comparador automatizado espera la referencia 1.2.4.

## Comparar dos ensayos

Seguir el [protocolo de banco](LEEME.md#ensayo-propuesto-de-aceptación) y sus condiciones previas de seguridad. Usar la misma A2, pack, instrumento, perfil acústico, brillo, volumen, red, temperatura y estado inicial de carga. Repetir el mismo guion de voz con marcas relativas idénticas. Registrar el consumo completo, incluido el reposo. Alternar el orden entre repeticiones.

En cada carpeta conservar los tres archivos del protocolo. Añadir a `ensayo.json` dos campos.

- `halo` vale `"1.2.4"` en la referencia y `"adaptativo_30"` en el candidato. La referencia buscaba 16,7 fps al escuchar. Durante la respuesta esperaba unos 40 ms además del tiempo de cada cuadro. Revisar las trazas de frecuencia real de cada estado por separado.
- `interaccion_ms` contiene la duración total observada de las interacciones en milisegundos enteros, incluidas las espurias. Usar las trazas del firmware. No sustituir el tiempo observado por el planificado.

Desde esta carpeta, con Python 3.9 o posterior, ejecutar lo siguiente.

```sh
python3 -B halo_ab.py mediciones/referencia mediciones/candidato
python3 -B -m unittest -v
```

El [comparador](halo_ab.py) aplica el [analizador](analizar.py) a ambos registros de 72 h. Comprueba las condiciones declaradas y compara el calendario de frases. Hay dos resultados independientes.

- **Carga relativa.** Resta la carga de referencia a la del candidato. Incluye el error de ambas mediciones en el peor caso y protege el redondeo del analizador. Si el máximo de la diferencia es cero o negativo, informa `sin_aumento`. Si el mínimo es positivo, indica `aumento`. Si los intervalos se solapan sin resolver el signo, indica `inconcluso`. Un cambio en el tiempo de uso, aciertos, falsas activaciones o incidencias de banco impide atribuir el ahorro al halo.
- **Objetivo de 72 h.** El candidato debe superar las comprobaciones de carga, tensión, continuidad y voz del protocolo. Puede cumplir el objetivo aun consumiendo más que la referencia.

La salida es 0 cuando se cumplen ambos criterios, 1 si alguno falla o queda pendiente y 2 ante datos inválidos. El resultado se limita al perfil ensayado. Verificar físicamente la fluidez, la equivalencia del servicio y la capacidad del pack antes de extrapolar a otras condiciones.
