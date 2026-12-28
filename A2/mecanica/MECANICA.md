# Còdol A2 · Montaje en 64 × 70 × 24 mm

**Se puede construir la maqueta de ajuste.** El cálculo deja 0,59 mm de altura libre. El riesgo decisivo es el paso del flex por encima del USB. La primera curva dispone de sólo 0,13 mm de margen horizontal sobre el mínimo calculado y falta confirmar el radio admisible. Antes de cerrar utillaje hay que probar pantalla, clavija, antena, altavoz y una galga inerte de batería.

[Cotas_A2.svg](Cotas_A2.svg) contiene dos plantas a escala 1:1 y el detalle del flex a 5:1. Imprimir al 100 % y comprobar la cota de 64 mm. Ambas plantas se miran desde el frontal. Todas las cotas son milímetros, con origen en el centro de la cara F.Cu, X positivo a la derecha, Y hacia USB y Z hacia el usuario.

## 1. Forma y presupuesto vertical

Usar un rectángulo redondeado de radio exterior 8 en el nivel de la batería y una transición a radio 4 en la zona de pantalla. Reservar 1,20 de pared y 0,40 de montaje por lado. El área útil en planta mide 60,80 × 66,80. El círculo de la placa Ø60 deja 0,40 en X. El rectángulo que envuelve la pantalla deja 0,422 en su esquina más ajustada con R4. Mantener R8 a esa altura invadiría 1,210. Una elipse de 64 × 70 falla incluso sin paredes en la esquina del pack, donde (24,5/32)² + (31,5/35)² = 1,396 > 1. Conservar apoyos planos y sin nervios, tornillos ni salientes dentro de los volúmenes reservados.

| Elemento, desde el frontal | Reserva | Condición |
|---|---:|---|
| Labio protector | 0,30 | Propuesta |
| ER-TFT021-1 con táctil | 4,15 | Plano del vendedor |
| Variación y asiento del conjunto | 0,20 | Provisional |
| F.Cu a la posterior de pantalla | 5,10 | Objetivo, medir la altura de salida del flex por separado |
| PCB JLC06161H-3313 de seis capas | 1,76 | 1,60 nominal con 10 % supuesto |
| Separación aislante en el dorso | 1,20 | Incluir soldaduras, adhesivos y soporte |
| Pack protegido | 8,10 | Máximo del plano genérico |
| Expansión en servicio | 1,00 | Supuesto pendiente de confirmación por el fabricante |
| Tapa y reserva de cierre | 1,60 | 1,20 de pared y 0,40 de tolerancia total |
| **Consumo total de altura** | **23,41** | **Restan 0,59 hasta 24** |

La cámara de batería abarca Z −2,96 a −12,06 en la hipótesis más gruesa. Verificar los pines pasantes de J2, pestañas, soldaduras y mazos en ese espacio. No compensar un exceso de altura comprimiendo el pack. Si el fabricante exige más expansión que la prevista o cambia el grosor del pack equipado, rehacer el cálculo antes del cierre.

## 2. Batería y mazo

**Candidata principal** · [Liter Energy 804060](https://liter-energy-battery.com/product/3-7v-2500mah-804060/) de 3,7 V, 2.500 mAh y PCM. El [plano A00, secciones 3 y 4](https://liter-energy-battery.com/wp-content/uploads/2026/12/Liter-804060-2500mAh-specification.pdf) da 40 ±1 × 62 ±1 × 8 ±0,1. El plano genérico muestra dos hilos. La tienda permite especificar tres con NTC de 10 kΩ a 25 °C, B25/50 de 3.435 K y opción ±1 %. El precio base visto fue 6,40 USD por una, 5,12 por unidad desde cuatro, 4,48 desde diez, 3,84 desde cincuenta y 3,20 desde cien. Falta valorar la variante, impuestos y transporte. No se ha cursado pedido.

1. Usar una galga de **41 × 63 × 8,10** centrada en **(+4, 0)**. Los extremos quedan en X −16,5 a +24,5 e Y ±31,5, con 1,872 libres en la esquina crítica. Reservar expansión por separado.
2. Orientar la salida del mazo hacia el canal este, con retención aislante y sin cruzar la boca del USB, el altavoz, la antena ni el conducto del micrófono. Verificar el recorrido hasta J3 y la longitud útil de los hilos. Proteger los bordes, mantener despejadas las zonas de expansión y evitar tracción en la salida del PCM.
3. Exigir plano de la variante montada con PCM, aislamiento, NTC, salida de hilos y conector. Contrastar el orden real de BAT+, NTC y GND con J3 y verificar el retorno del NTC, su curva y sus tolerancias. La ficha de dos hilos no acredita esas propiedades.
4. Supeditar cualquier carga al circuito y ensayos de [potencia](../potencia/). La tienda indica carga estándar de 0,2 C, máxima de 0,5 C y 0 a 45 °C. Conciliar el límite de tensión de 4,2 V con las tolerancias del cargador y del PDF. No puentear la protección térmica.

**Alternativa de compra** · [YDL804060](https://ydlbattery.com/products/804060-2500mah-lithium-polymer-battery), [ficha técnica](https://ydlbattery.com/cdn/shop/files/YDL-804060-2500mAh-specification-20261209.pdf?v=11029537797299792307). Ofrece 2.500 mAh, PCM y dimensiones nominales de 8 × 40 × 62. Se observaron 4,62 USD por unidad con mínimo de diez, 46,20 USD en total antes de extras. La versión estándar lleva dos hilos. La posibilidad de tres contactos requiere comprobar el sensor, la curva, el cableado y la envolvente antes de considerarla equivalente.

## 3. Acústica posterior

- **MK1** mantiene su taladro de Ø0,50 en (−20,708, −16,72). Proponer un conducto recto hacia la tapa en −Z, con diámetro exterior 4 e interior inicial 1,8. Quedan 4,208 al centro desde el borde del pack y 2,208 hasta el exterior del conducto. Sellar en ambos extremos sin invadir el puerto. Evaluar membrana, atenuación, resonancias y obstrucción al apoyar la pieza. El trazado recto permite prescindir de un codo lateral.
- **Altavoz** [XHXDZ 1510-8Ω1W-L60MM, LCSC C49246975](https://www.lcsc.com/product-image/C49246975.html?whichImg=0), [plano y potencia en secciones 3 y 8](https://datasheet.lcsc.com/datasheet/pdf/15c4bfd9bc30687ce237476a675adc4c.pdf?productCode=C49246975). Es de 8 Ω ±20 %, 0,8 W nominales y 1 W máximo. Referencia de precio de 0,2325 USD desde cinco, 0,1843 desde cincuenta y 0,1637 desde doscientas unidades, sujeto a existencias.
- Colocar el altavoz en la capa del pack, orientado hacia una rejilla posterior. El cuerpo de 10 ±0,2 × 15 ±0,2 × 3,5 ±0,3 se centra en (−23,5, +5). Reservar una cuna de 12 × 20 y hasta 9,10 de profundidad en X −29,5 a −17,5 e Y −5 a +15. Quedan 0,90 a pared útil, 1,00 al pack y 9,72 al conducto. Comprobar la lengüeta sin cota y los hilos de 60 ±3 antes de mecanizar. Usar junta y cámara separada del micrófono. Ambas líneas de J4 son activas. Mantenerlas aisladas de masa y comprobar potencia y distorsión sobre carga antes de instalar el transductor.

## 4. Antena y coaxial

Reservar una superficie plana no metálica en la cara interior norte, opuesta al USB, para la [Ebyte TX2400-FPC-2509](https://www.cdebyte.com/products/TX2400-FPC-2509/1). Mide 25 × 9 con IPEX-1, cable estándar de 100, 50 Ω y 2 dBi en 2,4 GHz. [RobotShop](https://www.robotshop.com/products/ebyte-tx2400-fpc-2509-fpc-antenna) indicaba 0,34 USD. Centrar en (−10, −33,8, +2,5) con ancho según X y alto según Z. Dejar libre X −22,5 a +2,5 y Z −2 a +7. La arista del pack está a 2,30 en Y antes de descontar adhesivo, antena y tolerancias. Medir su efecto sobre la antena.

El [plano del ESP32-S3-WROOM-1U](https://documentation.espressif.com/esp32-s3-wroom-1_wroom-1u_datasheet_en.pdf) da 18 × 19,2 y altura 3,2 ±0,15. Reservar el cuerpo entre Y −22,25 y −2,75. La conexión se estima en (+6, −19,79). El dibujo propone 100 de recorrido plano desde (−10, −33,15) hasta ese punto. Avanzar al este hasta X +16,5, girar R6,5, bajar por X +23 hasta Y −1,677, retornar por R5,25 y subir por X +12,5 hasta Y −13,29. Un cuarto de círculo R6,5 final alcanza U1.

Confirmar con muestras la posición de salida, la equivalencia del conector, la altura acoplada, el radio admisible y el diámetro real del cable. El recorrido sólo demuestra espacio de planta. Medir el paso en Z frente a todos los componentes y a la pantalla. Suprimir cualquier presión sobre el conector. Si la ruta falla, el fabricante admite personalizar la longitud. Probar rendimiento y conformidad de radio con la caja cerrada y en mano. La ganancia por sí sola no acredita el conjunto.

## 5. Pantalla, flex y USB

Desplazar el centro activo del [ER-TFT021-1, plano p. 6](https://www.buydisplay.com/download/manual/ER-TFT021_Datasheet.pdf) **0,50 hacia USB**. El táctil de 59,26 × 61,27 ocupa X ±29,63 e Y −29,15 a +32,12. La salida está en Y +32,12. El flex mide 27,01 ±0,50. Verificar dónde se sitúan los componentes del tramo de 13,71. Al plegar, el posible saliente de 1,35 pasa a mirar a la placa. Evitar cualquier curvatura sobre zonas rígidas.

- [J1 FH12A](https://www.hirose.com/en/product/p/CL0586-0557-8-55) sigue en Y +12,25. Su boca queda en +16,45 y la punta insertada en +11,45. Reservar los 5,00 de refuerzo rectos. Medir la cota de entrada. El cálculo usa Z +1,50 como hipótesis.
- [J2 USB4105](https://gct.co/connector/usb4105) está en Y +26,325. El cálculo ocupa de +22,65 a +30 con altura 3,31. Reservar 0,20 de paso sobre la chapa y hasta 1,35 de resalte. El plano del flex alcanza así Z +4,86. Quedan 0,24 hasta Z +5,10 antes de espesor y tolerancias.
- Con Z de salida +5,10 e hipótesis de giro de 180° de radio 1,00, la tangente inferior cae en Z +3,10. La pared útil deja 0,28 al giro y la boca de J2 está retranqueada 5,00 del exterior. Recortar el túnel de acceso según clavija y sobremolde reales. Verificar inserción y extracción sin tocar la cinta, también al mover el cable.
- El tramo horizontal inicial de 2,12 admite una S de radio 1,078 y longitud 2,989 para subir 1,76. Al centrar la pantalla sólo habría 1,62, insuficiente para mantener radio 1. Una segunda S de radio 3,700 baja a la boca en 6,20 de proyección. El total da π + 2,989 + 7,35 + 7,350 + 5 = **25,831**. Sobran 0,679 con flex corto, 1,179 nominal y 1,679 con el largo. Hay que acomodar ese sobrante sin pinzar ni tensar. La primera S tiene sólo 0,135 de reserva horizontal. Si se exige R1,25, el diseño propuesto deja de cumplir esa condición.

**Prueba de cierre.** Antes de alimentar, montar las galgas, conectar y cerrar J1, instalar el coaxial y probar con la tapa y el cable USB reales. Revisar a contraluz radios, asiento, inserción, aislamiento, presión, puertos y salientes. Si falla el paso, replantear J2 o solicitar un flex definido para esta ruta. No forzar el pliegue. Cerrar la geometría sólo después de confirmar con el proveedor el radio, la posición de rígidos y las cotas Z.

## Reproducción del análisis

Ejecutar `python3 -B envolvente.py` desde esta carpeta. Produce [margenes.csv](margenes.csv) y [flex.csv](flex.csv), con 96 combinaciones de desplazamiento, cotas Z, radio y saliente. Los decimales de los CSV usan punto. Para cada S con proyección L y desnivel h ≤ L, el radio es (L² + h²)/(4h) y el desarrollo es 4R·atan(h/L). Para h > L se emplean dos cuartos de círculo y un tramo vertical. Un margen S negativo indica que el radio calculado baja del mínimo supuesto. Un margen de longitud positivo indica material sobrante. Los cálculos no demuestran holgura tridimensional ni resistencia a fatiga.
