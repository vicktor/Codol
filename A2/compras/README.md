# Còdol A2 · Compras y coste

Abrir [Calculadora.html](Calculadora.html) en un navegador tras descargarla. El [inventario de compra](Componentes_A2.csv) contiene 44 referencias con posición, cantidad, precio en dólares, condiciones y enlaces. Las primeras 39 corresponden a las 79 piezas montadas en fábrica. Las otras cinco son el panel, el pack, el altavoz, la antena y el pulsador. Para encargar el montaje usar [la BOM de JLCPCB](../JLCPCB/Codol_A2_BOM.csv) y [el CPL](../JLCPCB/Codol_A2_CPL.csv).

## Cotización de cinco placas

El [comparador de lotes](Presupuesto_Codol_A2.html) parte del presupuesto de 32,00 USD por las placas y 221,79 USD por el montaje y piezas. Los 253,79 USD equivalen a 50,76 USD por placa montada, antes de añadir los accesorios. Preparación, plantilla y carga de alimentadores suman 94,47 USD del lote (18,89 USD por unidad). Con el cambio y los accesorios del comparador se llega a unos 72,43 € por equipo, aún sin carcasa, transporte ni impuestos. Los otros tamaños de lote requieren nueva cotización.

## Estimación del 28 de diciembre de 2026

El cálculo emplea 1,0677 USD/EUR como [cambio de referencia](https://www.ecb.europa.eu/stats/policy_and_exchange_rates/euro_reference_exchange_rates/html/eurofxref-graph-usd.es.html). Los precios proceden de distintos proveedores. En las filas sin tramo publicado se ha usado el precio anunciado «desde». Todos los importes son estimaciones, pendientes de verificar en el carro y con el fabricante.

| Por equipo, lote de 100 | USD | EUR aprox. |
|---|---:|---:|
| Componentes de placa | 16,0259 | 15,01 |
| [EastRising ER-TFT021-1 con táctil](https://www.buydisplay.com/catalog/product/view/id/1987/s/480x480-round-ips-tft-lcd-display-2-1-inch-capacitive-touch-circle-screen/category/210/) | 18,6700 | 17,49 |
| [Liter 804060 2500 mAh](https://liter-energy-battery.com/product/3-7v-2500mah-804060/) base | 3,2000 | 3,00 |
| Altavoz, antena y pulsador | 0,5357 | 0,50 |
| **Materiales** | **38,4316** | **35,99** |
| Montaje orientativo | 1,4799 | 1,39 |
| **Subtotal** | **39,9115** | **37,38** |

**Quedan 2,62 € hasta 40 €.** Faltan el circuito desnudo de seis capas, panelización, control de impedancias, acabado y tratamiento de vías, inspección, posibles recargos por suministro o intervención manual, la variante exacta de batería con sonda, mazos, aislante, soporte, carcasa, fijaciones, pruebas, mermas, transporte e impuestos. No se asigna un coste cero a esas partidas. El coste de servicios remotos y del alojamiento del servidor va aparte. Con un solo equipo, solo cambiando las tarifas publicadas de pantalla y pack a 20,87 y 6,40 USD, los materiales ya sumarían unos 41,05 € antes de revisar los mínimos del resto de proveedores.

Con [tarifas Standard de JLCPCB](https://jlcpcb.com/help/article/pcb-assembly-price), la simulación reparte 25,56 USD de preparación, 8,21 de esténcil y 39 × 1,53 de alimentadores entre 100 unidades. Suma por equipo 341 × 0,0016 USD por uniones. Es una aproximación. JLCPCB clasifica las operaciones, el tratamiento de los anclajes y los conceptos de inspección. Si la oferta agrupa placa, componentes y servicio, desglosarla antes de introducirla. No sumar dos veces la BOM.

## Antes de comprar

- Verificar especialmente stock y precio de C15849, C1591 y C3020560. La consulta de LCSC mostraba cero piezas. El inventario para ensamblaje en JLCPCB puede diferir. Verificar los 39 códigos en Matched Parts y que se cubran las 79 posiciones. No aceptar equivalentes sin revisar huella y especificación.
- El precio de L1 usa la tarifa de Coilcraft para 100. Con 3,6296 USD de LCSC en vez de 1,60 se añaden 1,90 € por equipo. Consultar aprovisionamiento y mínimo.
- Solicitar únicamente el panel con táctil, sin placa HDMI, cable USB ni conector ZIF extra. Comprobar la orientación y el plegado con la [plantilla de J1](../pantalla/J1_plantilla_1a1.pdf) y las [cotas](../mecanica/MECANICA.md).
- Solicitar al fabricante ficha de pack protegido de tres hilos con NTC de 10 kΩ B3435 y tolerancias. La tarifa base no acredita esta variante. No comprar un lote ni conectar una celda antes de cerrar las [condiciones de carga y descarga](../potencia/POTENCIA.md).
- La lista incluye todas las piezas electrónicas de esta versión. Los consumibles y la carcasa dependen del cierre mecánico y del proveedor. Reservar un mazo de tres vías para el simulador, dos conductores para SW1, aislamiento, alivio de tracción, soporte de pulsador, material acústico de junta, adhesivo y separadores compatibles con el espacio libre. No elegir espesor ni tornillería hasta verificar la maqueta.
