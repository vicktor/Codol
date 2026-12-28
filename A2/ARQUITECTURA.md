# ¿Qué hacen las 79 piezas de la A2?

El ESP32-S3 ejecuta la animación, lee el tacto, detecta la voz, compara la palabra de activación y gestiona el audio y el wifi. El servidor opcional procesa la consulta y devuelve voz. El panel externo presenta los píxeles que genera el ESP32. Ninguno de los dos puede gestionar por sí solo la carga del pack, alimentar el altavoz o adaptar todas las tensiones.

| Bloque | Referencias | Trabajo |
|---|---|---|
| Procesamiento y radio | U1 | ESP32-S3-WROOM-1U-N8R8 con memoria y conexión de antena externa. |
| Energía | U2, U3, L1, U11 | Selección de la fuente y carga, conversión a 3,3 V y supervisión de temperatura mediante NTC. Requiere validar el conjunto con el pack. |
| Entrada de voz | MK1, U4, U5, U6 | Micrófono digital, regulador de 1,8 V y adaptación a los niveles del ESP. |
| Salida de voz | U7 | Convierte audio digital I²S y entrega potencia al altavoz. |
| Pantalla y control | J1, U8, U9 | Flex de 40 contactos, expansión de señales auxiliares y corte de alimentación del panel. El bus RGB ya ocupa 20 GPIO del ESP. |
| USB-C | J2, D1, D2 | Conector y protección de las dos líneas de datos frente a descargas electrostáticas. |
| Conmutación | Q1 a Q4 | Control de retroiluminación (Q1), aislamiento del bus táctil (Q2 y Q3) y habilitación de carga (Q4). |
| Polarización y filtrado | 33 resistencias y 26 condensadores | Fijan niveles, corrientes y umbrales, filtran ruido y amortiguan picos de consumo junto a cada circuito. |

La [BOM](JLCPCB/Codol_A2_BOM.csv) agrupa 79 posiciones en 39 códigos. Las 59 resistencias y condensadores suponen un 74,7 % del montaje. En el [modelo de compra](compras/Componentes_A2.csv) suman 0,8348 USD por equipo. El coste real del montaje depende también del número de referencias distintas y de la preparación de la línea.

Para reducir el plazo del primer prototipo conviene usar un equipo ya ensamblado. Para abaratar una futura placa propia conviene estudiar un micrófono compatible con 3,3 V y una pantalla con menos señales. Ambos cambios obligan a medir de nuevo consumo, latencia, ruido y respuesta de la palabra de activación. Mantener el circuito de carga y su supervisión hasta validar una alternativa completa.
