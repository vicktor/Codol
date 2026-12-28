# Còdol A2 · USB 2.0 Full Speed

**Resultado de diseño.** La sección paralela nominal da 91,13 Ω diferenciales con la malla fina del modelo bidimensional. El objetivo es 90 Ω ±10 % según [Espressif](https://docs.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32s3/pcb-layout-design.html). Queda pendiente la confirmación del proceso de fabricación y la medida del conjunto.

## Conectividad y geometría

Vista superior con la boca de [J2, GCT USB4105-GF-A](https://gct.co/connector/usb4105) hacia abajo. La numeración interna agrupa las patillas de potencia de la misma posición. Contrastar con el [plano del conector](https://xonstorage.blob.core.windows.net/pdf/gct_usb4105gfa_apr22_xonlink.pdf).

| Pads KiCad | Contactos | Función y comprobación |
|---|---|---|
| 1 y 12 | A2/B12 y B1/A22 | GND. Las cuatro patas de carcasa comparten el número 1. |
| 2 y 11 | A4/B9 y B4/A9 | VBUS a U2.13 con C4. |
| 3 y 9 | B8 y A8 | SBU sin conexión. |
| 4 y 10 | A5 y B5 | CC1 y CC2, cada uno a masa con su propia resistencia de 5,1 kΩ, R2 y R3. |
| 5 y 7 | B7 y A7 | D−, UDM a D1.1 y R16.1. R16 de 22 Ω a DM, U1.13, GPIO19. |
| 6 y 8 | A6 y B6 | D+, UDP a D2.1 y R15.1. R15 de 22 Ω a DP, U1.14, GPIO20. |

Se han añadido dos [TPD1E05U06DPYR](https://www.ti.com/lit/ds/symlink/tpd1e05u06.pdf) de protección de datos. El pad 2 de cada uno va a masa. El diseño no acredita inmunidad ESD de datos, CC, VBUS o carcasa. Las resistencias de CC identifican un consumidor. La gestión de la corriente de entrada se trata en [Potencia](../potencia/POTENCIA.md).

En A0 se cuentan seis vías en las redes USB. En A2 todos los segmentos de datos están en F.Cu, con ancho de 0,16 mm y sin vías. El tramo paralelo de referencia usa 0,40 mm entre centros y deja 0,24 mm de hueco. En curvas, derivaciones, ajuste de longitud y salidas a componentes varía el acoplamiento.

| Rama | U1 a resistencia | Red hasta J2 | Total de pistas |
|---|---:|---:|---:|
| D+ | 1,67500 mm | 42,20248 mm | 43,87748 mm |
| D− | 1,67500 mm | 42,20280 mm | 43,87780 mm |

La diferencia de 0,00032 mm es aritmética del CAD. La suma incluye los puentes hacia los contactos duplicados del conector. No incluye los cuerpos de las resistencias ni modela retardos, tolerancias de fabricación o discontinuidades.

Desde la carpeta A2, `python3 -B verificar_placa.py` lee los polígonos de GND de In1.Cu guardados y muestrea el eje y los dos bordes de cada segmento cada 25 µm como máximo. Las **10.677 muestras** quedaron sobre cobre de GND. El muestreo no demuestra la continuidad electromagnética del retorno, ni evalúa la sección de los pads o la calidad de las uniones. Al modificar la placa hay que rellenar y guardar las zonas antes de repetirlo. Véanse [A0](geometria_A0.txt) y [A2](geometria_A2.txt).

## Impedancia y sensibilidad

Apilado de referencia de [JLCPCB](https://jlcpcb.com/impedance), JLC06161H-3313 de seis capas y 1,6 mm nominales. De arriba abajo, cobre de 35 µm, prepreg 3313 de 99,4 µm, GND de 15,2 µm, núcleo de 0,55 mm, V33 de 15,2 µm, prepreg 2116 de 108,8 µm, SYS de 15,2 µm, núcleo de 0,55 mm, GND de 15,2 µm, prepreg de 99,4 µm y cobre inferior de 35 µm con refuerzo local de SYS en la parte sur. El modelo termina en el primer plano de masa.

El programa [impedancia.cpp](impedancia.cpp) resuelve el potencial en modo impar por volúmenes finitos y relajación sucesiva. Obtiene las capacidades por unidad de longitud de un conductor frente al plano y pared de simetría en vacío y con dieléctricos. Calcula Zdiff = 2 / (c √(C₀ C)). Se supone cobre rectangular, Dk 4,1 y máscara de Dk 3,8. El modelo aproxima el recubrimiento con 30,48 µm sobre el dieléctrico y 15,24 µm sobre el cobre y sus lados. Las fronteras se redondean a la malla. No incluye rugosidad, grabado trapezoidal, pérdidas, cobre vecino ni la transición al USB.

| Hipótesis | Resultado diferencial |
|---|---:|
| Malla 5 µm, dominio de 1.200 µm | 90,73 Ω |
| Malla 5 µm, dominio de 2.000 µm | 90,77 Ω |
| Malla 2 µm, dominio de 1.200 µm | 91,13 Ω |
| Malla 5 µm, sin máscara | 97,19 Ω |
| Dk 3,8–4,4 y ancho 145–175 µm manteniendo 400 µm entre centros | 84,29–98,43 Ω |

El [barrido](sensibilidad.csv) muestra que algunas hipótesis se acercan mucho a los límites de 81 y 99 Ω. Las variaciones son ilustrativas. Faltan, entre otras, las tolerancias del espesor prensado. Para reproducir la sección nominal desde esta carpeta, los argumentos son ancho, hueco, Dk, Dk de máscara, malla y dominio. Las longitudes se expresan en µm.

```sh
c++ -O3 -std=c++17 impedancia.cpp -o z
./z 160 240 4.1 3.8 2 1200
```

## Validación pendiente

1. Confirmar con fábrica el apilado, espesor prensado, acabado, máscara, geometría final de grabado e impedancia calculada. Revisar cualquier ajuste de ancho o hueco en el CAD. Pedir cupón de impedancia de la misma sección y medida TDR para 90 Ω ±10 %.
2. J2 se sitúa en (0, 26,325) respecto al centro de placa. Su boca llega a Y = 30. El hueco en la tapa requiere un rebaje de 5 mm. Verificar inserción y retirada en ambas orientaciones con el flex colocado.
3. En coordenadas locales de J2, confirmar los dos centradores sin metalizar de Ø0,65 mm en (±2,89, −2,605) y cuatro ranuras metalizadas en X = ±4,32. Las de Y = −3,105 miden 0,6 × 1,7 y las de Y = 1,075 miden 0,6 × 1,4 mm. En los cuatro pads exteriores de alimentación y masa se ha retirado 0,09 mm del extremo próximo al centrador. El cobre resultante de 0,60 × 1,06 mm deja una separación mínima nominal de 0,265 mm frente a los 0,175 del patrón inicial. **GCT y el montador deben aprobar el solape y la pasta.**
4. Una vez resuelta la alimentación según el [protocolo de banco](../potencia/BANCO.md), probar enumeración, tráfico sostenido, reconexión, suspensión y reanudación. Repetir con ambas orientaciones, distintos cables y carga simultánea de radio, audio y pantalla. Registrar reinicios, errores de transferencia, caída de VBUS y consumo del puerto.
5. Validar diagrama de ojo USB Full Speed y ensayos ESD con equipo apropiado sobre la unidad montada. Guardar capturas, identificación de unidad, firmware y condiciones.
