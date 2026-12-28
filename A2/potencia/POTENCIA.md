# Còdol A2 · Carga, alimentación y audio

**Solo para ensayos con simulador de batería y fuente limitada.** Entregar JP1 y JP2 abiertos. Mantener el pack real desconectado. Se han calculado márgenes y definido [pruebas de banco](BANCO.md). Faltan las mediciones de una placa montada y la aprobación del conjunto exacto de celda, protección, NTC y cargador.

## Decisión sobre la batería

La ficha comercial de la [Liter 804060 de 2500 mAh](https://liter-energy-battery.com/product/3-7v-2500mah-804060/) ofrece NTC opcional. Para esta evaluación se ha elegido la variante de tres hilos con protección, NTC de 10 kΩ y B25/50 de 3435 K. La página fija 0,2 C estándar y 0,5 C máximo en carga y descarga. Equivalen a 0,50 A y 1,25 A. También indica que no se cargue por encima de 4,20 V. Su [PDF A00, §§3.2, 4.1, 4.2 y 6](https://liter-energy-battery.com/wp-content/uploads/2026/12/Liter-804060-2500mAh-specification.pdf) describe una configuración genérica y da 0–45 °C, 4,20 ± 0,03 V y un tiempo estándar de 2,5–3,5 h. El límite inferior de disparo de la protección de sobretensión publicado es 4,230 V.

El BQ24074 puede regular entre 4,16 y 4,23 V. Su máximo supera el límite literal de la web y coincide con el disparo mínimo del protector genérico, sin margen. Su mínimo queda 10 mV por debajo de 4,17 V. La estimación de tiempo tampoco coincide con las cifras del PDF. **No se ha demostrado la compatibilidad.** Se necesita una especificación de la variante suministrable que resuelva la tensión, las corrientes, la terminación, el tiempo admisible, la protección, la curva R/T con tolerancias, el cableado y la posición térmica del sensor. La protección de la celda es un respaldo y no debe funcionar como terminación habitual.

Si el proveedor no acepta esta combinación, mantener A2 sin carga interna. Para una versión recargable, elegir un pack extraíble con conector polarizado y cargador externo cualificado expresamente para él. La batería se separaría físicamente del equipo antes de cargarla. Esta opción requiere adaptar el alojamiento y J3, y verificar la protección frente a conexión inversa. No conectar dos cargadores en paralelo. Un pack externo tampoco resuelve por sí solo las pruebas de corriente de descarga.

## Permiso de carga por temperatura

En A1, el BQ24074 medía directamente la NTC. Con 10 kΩ y B3435 ese circuito cortaría de forma típica cerca de 0,54 °C y 50,76 °C. El extremo caliente rebasa 45 °C. TI explica en el §9.3.6 que una red pasiva de serie y paralelo solo puede ensanchar la ventana. A2 mantiene TS conectado al sensor y añade un [TLV6700DDCR, U11](https://www.ti.com/lit/ds/symlink/tlv6700.pdf) para inhibir CE antes de alcanzar los límites.

| Función | Conexión de referencia |
|---|---|
| Sensor | J3.1 BAT, J3.2 NTC a TS de U2, J3.3 GND. El sensor del pack va de NTC a GND. |
| Divisor | Desde NTC, 150 kΩ hasta INA+ de U11.3, 620 kΩ de INA+ a INB− de U11.4 y 270 kΩ de INB− a GND. |
| Ventana | U11.5 en VBUS con 100 nF, U11.2 a GND. U11.1 y U11.6 unidos. Cada salida puede poner la red común a cero. |
| Retardo | Red común elevada con 100 kΩ a VBUS. Serie de 2,2 kΩ hacia puerta de Q4. En puerta, 220 nF y 1 MΩ a GND. |
| Inhibición | [Q4 BSS138 UMW](https://www.umw-ic.com/static/pdf/d5f8b893a0010bfa06be06b628c02618.pdf) con 1 puerta, 2 fuente a GND y 3 drenador hacia JP1. R22 de 10 kΩ eleva CE a SYS. Con JP1 cerrado, Q4 solo debe bajar CE dentro de la ventana y con alimentación válida. |

El comparador A actúa por tensión decreciente al calentarse y B por tensión creciente al enfriarse. Una NTC en cortocircuito debe activar A y una NTC abierta debe activar B. El divisor carga TS con 1,04 MΩ nominales. Su corriente se resta de la fuente de 72–78 µA antes de calcular la resistencia del sensor. La aproximación usa T en kelvin según 1/T = 1/298,15 + ln(R/R₂₅)/3435. Para cada evento se enumeran 512 combinaciones, 2048 en total.

| Evento | Mínimo °C | Típico °C | Máximo °C | R del sensor típica | TS típica |
|---|---:|---:|---:|---:|---:|
| Cortar por calor | 35,69 | 37,98 | 40,47 | 6,183 kΩ | 0,461 V |
| Rearmar tras calor | 35,42 | 37,59 | 39,79 | 6,270 kΩ | 0,467 V |
| Cortar por frío | 4,84 | 7,01 | 9,13 | 20,957 kΩ | 1,541 V |
| Rearmar tras frío | 5,07 | 7,33 | 9,68 | 20,663 kΩ | 1,520 V |

[ventana_ts.py](ventana_ts.py) resuelve las corrientes en ambos nodos y guarda los resultados en [umbrales_calculados.csv](umbrales_calculados.csv). Incluye los extremos de TS, los tres resistores al ±1 %, R₂₅ de la NTC al ±1 % asumido, B al ±1 %, U11 a 387–400 mV de bajada y 396–404 mV de subida, y corrientes de entrada de ±25 y ±15 nA tomadas como envolvente de cálculo a partir de las condiciones del §7.5. El típico desprecia esas corrientes. Los mínimos y máximos de eventos distintos pertenecen a combinaciones independientes.

Quedan 4,53 K en caliente y 4,84 K en frío frente a los límites de la celda en el modelo estacionario. Con resistores al ±1,5 % y R₂₅ al ±3 % los cortes se amplían a 35,09–41,08 °C y 4,21–9,76 °C. La constante B25/50 extrapolada a baja temperatura, la resistencia del retorno, fugas, contaminación, deriva, acoplamiento al cuerpo de la batería y retardo térmico pueden consumir ese margen. El corte más temprano también puede impedir cargar en un ambiente cálido. Verificar los dos sentidos del barrido con la curva real y con un simulador térmico en la carcasa.

### Encendido, desconexión y fallos

El [BQ24074, revisión N, §8.5](https://www.ti.com/lit/ds/symlink/bq24074.pdf) condiciona la corriente de TS a VIN por encima de UVLO y de VBAT + VIN(DT). No especifica CE en esa fila. El §9.3.6 describe el funcionamiento durante carga. **La presencia estable de la polarización con CE alto queda pendiente de banco.** Con JP1 abierto, VIN de 5 V, simulador de BAT y 10 kΩ de prueba se esperan unos 0,713–0,773 V en TS. Si no hay polarización o aparece solo por pulsos puede quedar bloqueado el arranque. Mantener JP1 abierto y rediseñar el sensor con polarización independiente en ese caso.

- Al conectar VBUS de 5 V y con salida libre, la puerta de Q4 tiende a 4,54 V. La constante de tiempo nominal de 20,4 ms da unos 3,42 ms hasta 0,7 V, frente a los 450 µs de arranque máximo especificado de U11 una vez superados 1,8 V. Es una estimación con el condensador inicialmente descargado. Los 0,7 V son un umbral de ensayo del transistor a 25 °C, sin garantía de conmutación instantánea de CE.
- En fallo, suponiendo la salida a 0,25 V, el ramal de 2,2 kΩ y 220 nF necesita unos 1,09 ms hasta 0,7 V. La histéresis típica es pequeña. Verificar ruido y conmutaciones repetidas. Si falla U11 en alta impedancia o se interrumpe el divisor puede aparecer un permiso indebido. Ambos circuitos usan el mismo sensor.
- Al retirar VBUS, U11 fuerza OUTA bajo durante parte de la caída. Por debajo de su tensión de arranque las salidas son indeterminadas. El resistor de 1 MΩ deja una descarga definida de la puerta. Aislado, ese camino ideal tardaría unos 411 ms desde 4,54 V hasta 0,7 V. No constituye un máximo garantizado con VBUS residual o fugas. TI especifica un retardo típico de 20 ms en la pérdida de entrada bajo las condiciones del §8.5 y lo explica en el §11. Con entrada ausente en régimen, BAT alimenta SYS. CE no desconecta BAT.
- Al volver a conectar el cable rápidamente la puerta puede conservar carga. Medir CE e IBAT en arranques, microcortes y reconexiones con el sensor fuera de ventana. Con JP1 abierto, CE solo está garantizado como alto cuando su tensión alcanza 1,4 V. Un arranque con SYS todavía bajo requiere comprobación.
- Un cambio de CE reinicia los temporizadores de U2 según el §9.3.5.6. Una suspensión térmica interna por TS los pausa. El camino externo no conserva necesariamente el tiempo acumulado. Si el pack exige un máximo absoluto se necesita un corte independiente que no se rearme por CE, reconexión breve o reinicio del firmware. No habilitar carga en producto hasta resolver esta condición.

## Carga de U2 y calor

Condiciones de cálculo tomadas de los §§8.5, 9.3.5 y 12.3 de TI. R4 de 2,21 kΩ ±1 %, R21 de 69,8 kΩ ±1 % e ITERM abierto. La corriente rápida programada es KISET / R4. La fórmula de temporización rápida es 10 × R21 en kΩ × KTMR en s/kΩ. Los parámetros de carga no garantizan la corriente disponible en USB.

| Magnitud | Mínima | Típica | Máxima |
|---|---:|---:|---:|
| Consigna rápida | 357,1 mA | 402,7 mA | 445,6 mA |
| Precarga | 31,4 mA | 39,8 mA | 48,4 mA |
| Terminación USB500 | 32,1 mA | 40,3 mA | 49,0 mA |
| Terminación USB100 | 9,6 mA | 13,3 mA | 17,8 mA |
| Precarga temporizada | 41,5 min | 55,8 min | 70,5 min |
| Carga rápida temporizada | 6,91 h | 9,31 h | 11,75 h |

EN2 está bajo. JP2 abierto selecciona 90–100 mA de entrada. JP2 cerrado selecciona 450–500 mA, exclusivamente con fuente de banco autorizada. R5 de 3,24 kΩ no fija el límite en esos modos. Los puentes no hacen negociación USB ni gestionan la suspensión. A 450 mA disponibles y 445,6 mA de consigna quedan apenas 4,4 mA para el resto. El BQ reduce la carga en limitación y la batería puede aportar corriente.

Dividir 2500 mAh por 402,7 mA da 6,21 h ideales antes de considerar la fase de tensión constante y las cargas del producto. Con 357,1 mA da 7,00 h, ya por encima del temporizador más corto. La regulación térmica y el reparto de potencia pueden prolongar el reloj de protección. Ninguno de estos cálculos acredita tiempo de carga ni terminación aceptables.

Para el regulador lineal de U2, P ≈ (VIN − VSYS)·ISYS + (VIN − VBAT)·ICARGA. A 5,0 V con SYS de 4,4 V y 50 mA, BAT de 3,4 V y 403 mA resultan 0,675 W. Con 5,25 V, SYS de 4,4 V y 40 mA, BAT de 3,11 V y 445 mA resultan 0,986 W si hay corriente suficiente. La placa de referencia de 44,5 K/W daría aumentos de 30 y 44 K. El resultado depende del cobre, las vías, el montaje y la carcasa. La regulación de unión a 125 °C no protege la celda frente a 45 °C.

## Convertidor y presupuesto simultáneo

El [TPS63001DRCR de TI](https://www.ti.com/lit/ds/symlink/tps63001.pdf) sustituye al TPS63031 de A1. TI anuncia hasta 800 mA en elevación con VIN > 2,4 V y 1,2 A en reducción desde 3,6 V. Se adopta **600 mA de carga total en V33 como objetivo de ensayo**. El consumo de U7 y la retroiluminación se suma en SYS. Medir el máximo y los pulsos de corriente del conjunto en J3, incluida la transición al retirar el cable USB.

Se estima I_SYS = 3,3·I_V33/(η₃·SYS) + P_audio/(η₇·SYS) + I_aux. Se toman 80 mA hipotéticos de cargas directas adicionales, rendimientos del 85 % y 80 % o, para explorar sensibilidad, 80 % y 70 %. El modelo no incluye pulsos, corriente propia del BQ, pérdidas del cable ni margen térmico. Los ejemplos de audio son potencias medias sobre 8 Ω por debajo del techo ideal de una sinusoide diferencial SYS²/16. Comprobar potencia, impedancia y distorsión reales antes de fijar la ganancia.

| SYS | V33 | Audio | I_SYS estimada | I_SYS con menores rendimientos |
|---:|---:|---:|---:|---:|
| 2,8 V | 600 mA | 0,40 W | 1,090 A | 1,168 A |
| 3,2 V | 600 mA | 0,50 W | 1,003 A | 1,077 A |
| 3,7 V | 600 mA | 0,75 W | 0,963 A | 1,039 A |
| 4,1 V | 600 mA | 1,00 W | 0,953 A | 1,032 A |

A 2,8 V, subir la carga de V33 a 800 mA con 0,4 W de audio exigiría unos 1,368 A en el primer supuesto. Ya excede los 1,25 A provisionales de la batería. Cerca de 2,5 V también puede excederse el presupuesto a 600 mA. Reducir concurrencia y volumen si SYS cae por debajo de 2,8 V. El apagado por subtensión de U3 queda muy por debajo del necesario en una LiPo. Antes de usar una batería se debe definir y probar un corte acorde al pack que preserve además el mínimo de 2,5 V en U7. El silenciamiento por software deja la alimentación conectada.

**Comprobación de U3.** FB a V33, PS/SYNC a GND para ahorro, EN y VIN en SYS. VINA comparte SYS con 100 nF locales como desacoplo. La figura 2 de TI propone 100 Ω de aislamiento y 2,2 µH. La [EVM de familia, figura 9](https://www.ti.com/lit/ug/slvu156/slvu156.pdf) une VINA a VIN. A2 mantiene [Coilcraft XFL3012-152MEC](https://www.coilcraft.com/getmedia/f76a3c9b-4fff-4397-8028-ef8e043eb200/xfl3012.pdf) de 1,5 µH ±20 % y DCR máxima de 72 mΩ. Con 1,2 µH, 1,25 MHz del §6.5 de TI, SYS de 2,8 V y 600 mA a 3,3 V con η₃ de 85 %, la media estimada de entrada es 0,832 A y el rizado de 0,283 A pico a pico. La corriente de pico estimada es 0,973 A. Con un 20 % adicional se obtienen 1,168 A, frente a los 1,3 A de referencia del inductor para perder el 10 % de inductancia. A 2,5 V se obtendrían 1,361 A con el mismo margen. Estas cifras no demuestran estabilidad ni saturación en caliente. Medir arranque, cambio de modo, ruido de VINA, rizado y respuesta a escalones. Verificar los 10 µF nominales de entrada y 2 × 10 µF de salida bajo polarización y temperatura. TI recomienda al menos 4,7 µF a la entrada y 15 µF nominales a la salida.

## Amplificador

El [MAX98357AETE+T, pp. 4–7, 15–19 y 33](https://www.analog.com/media/en/technical-documentation/data-sheets/max98357a-max98357b.pdf) funciona con SYS de 2,5–5,5 V. Las entradas digitales BCLK, LRCLK y DIN aceptan directamente 3,3 V. Requieren al menos 1,3 V en alto y como máximo 0,6 V en bajo. GAIN_SLOT a SYS selecciona 6 dB. La entrada SD_MODE tiene un límite absoluto de VDD + 0,3 V. R25 de 22 kΩ en serie desde AMP_EN y R12 de 100 kΩ a masa forman un divisor con los 92–108 kΩ internos. Para una salida del [TCA9534](https://www.ti.com/lit/ds/symlink/tca9534.pdf) entre 2,4 y 3,5 V, y resistencias al ±1 %, resultan 1,637–2,470 V en alto, típico 2,292 V. El canal izquierdo queda seleccionado por encima de 1,5 V. Duplicar el audio mono en las dos ranuras. Verificar menos de 80 mV en apagado, también durante el arranque en alta impedancia del expansor.

Desacoplar U7 con 100 nF y 10 µF junto a sus pines. La salida es en puente. No conectar SPKP ni SPKN a masa. Los relojes son compartidos con el micrófono. Usar I²S estándar de la versión A. Establecer los relojes y datos a cero de audio antes de habilitar el amplificador. Al parar, silenciar, apagar y detener BCLK antes o al mismo tiempo que LRCLK. Analog Devices advierte de posible salida continua elevada si desaparece LRCLK mientras BCLK sigue presente. Para la primera prueba elegir 16 kHz, dos ranuras de 24 bits y BCLK de 768 kHz, sujeto a validar el formato común del micrófono.

## Verificación digital repetible

Ejecutar en este directorio con Python 3.8 o posterior. [presupuesto.py](presupuesto.py) genera [escenarios.csv](escenarios.csv). El inspector [verificar_potencia.py](verificar_potencia.py) contrasta directamente el PCB con un mapa independiente.

```sh
python3 -B ventana_ts.py --csv umbrales_calculados.csv
python3 -B presupuesto.py --csv escenarios.csv
python3 -B verificar_potencia.py ../KiCad/Codol.kicad_pcb
```

En la placa A2 revisada coincidieron 212 terminales, 39 valores nominales y 16 muestras de centros y tamaños de pad. Se comprobaron además las rotaciones físicas de D1, D2 y L1 y la pasta central de U2, U3 y U7. Cada red LX mide 2,563 mm con ancho de 0,29 mm y sin vías. SYS y VBUS incluyen tramos de 0,15 mm y también cobre más ancho. La suma de longitudes de ramas no determina las pérdidas de un camino real. Comprobar las caídas con carga. Hay cuatro taladros de 0,2 mm en cada pad central de U2 y U3 y uno en U7. Acordar con el montador el proceso para vías bajo pasta, perfil de reflujo e inspección de vacíos antes de fabricar.
