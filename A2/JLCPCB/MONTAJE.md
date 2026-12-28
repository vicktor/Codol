# Còdol A2 · Fabricación, soldadura y primera puesta en marcha

**Destino de esta revisión | Prototipo de banco con simulador de batería.** Las comprobaciones de archivos han pasado. Quedan por aprobar el proceso de vías bajo pad, el conector USB modificado, el montaje real de la pantalla y los ensayos eléctricos y térmicos. Dejar **JP1 y JP2 abiertos**, sin batería real. No se ha cursado ningún pedido.

Para leer todas las posiciones, mirar la cara de componentes con **USB abajo**, el módulo ESP32 arriba y los contactos de J3 a la derecha. Coordenadas en mm con origen en la esquina inferior izquierda del cuadrado que circunscribe la placa. X crece a la derecha, Y hacia arriba y el centro del disco está en (30, 30). La [vista de montaje](../KiCad/Montaje.svg) y la [imagen superior](../KiCad/Vista_A2.png) ayudan a localizar las referencias.

**Trabajo manual tras el montaje.** Siete uniones en placa, tres en J3, dos en J4 y dos en SW1. Si el pulsador se entrega desnudo hay que soldar dos terminales adicionales fuera de la placa. Pantalla y antena se enchufan. En los 79 componentes de fábrica contamos 335 pads SMD numerados, dos anclajes en J1 y cuatro patas de blindaje en J2, unas 341 uniones. Las 21 vías térmicas y las aberturas de pasta divididas no cuentan como soldaduras adicionales.

## 1. Archivos y opciones de placa

| Entrega | Uso |
|---|---|
| [Codol_A2_RS274X_Bauber_2027.zip](Codol_A2_RS274X_Bauber_2027.zip) | Subir únicamente este ZIP. Contorno circular en .gko y marca bauber.xyz 2027 en .gbo. |
| [Codol_A2_BOM.csv](Codol_A2_BOM.csv) | 39 líneas de piezas agrupadas, 79 posiciones individuales. |
| [Codol_A2_CPL.csv](Codol_A2_CPL.csv) | 79 referencias diferentes en cara superior. Los centros y ángulos concuerdan con [Posicion_KiCad.csv](../KiCad/Posicion_KiCad.csv) módulo 360°. |
| [Componentes_A2.csv](../compras/Componentes_A2.csv) | Identificación, abastecimiento y accesorios manuales. Usar la BOM de arriba para cargar la lista de montaje. |

Hay **94 huellas**. Las 15 exclusiones del montaje automático son J3, J4, SW1, JP1, JP2 y TP1 a TP10. No colocar componentes ni depositar pasta en ellas. J1 y J2 sí forman parte del montaje. No sustituir piezas por equivalentes sin revisar huella, orden de pines, tolerancias, encapsulado, límites eléctricos y disponibilidad en el proceso elegido.

1. Seleccionar una placa única circular Ø60 mm en FR-4, seis capas y 1,6 mm nominales. Confirmar el apilado [JLC06161H-3313](https://jlcpcb.com/impedance) sin sufijos. El orden es F.Cu, GND, V33, SYS, GND y B.Cu. El CAD utiliza cobre exterior de 35 µm e interior de 15,2 µm. Los dieléctricos, en orden, miden 0,0994 / 0,55 / 0,1088 / 0,55 / 0,0994 mm.
2. Pedir control de impedancia de D+/D− sobre la primera masa interior. El objetivo es 90 Ω diferenciales ±10 %. La sección paralela de A2 mide 0,16 mm de ancho por pista y 0,24 mm de hueco. Revisar cualquier ajuste de fabricación y solicitar comprobación por cupón. El [barrido calculado](../usb/sensibilidad.csv) no sustituye la medida.
3. Elegir **PCBA Standard, solo cara superior**. El disco no trae raíles de proceso. Acordar con JLCPCB un panel de fabricación con [raíles de al menos 5 mm y fiduciales](https://jlcpcb.com/help/article/how-to-add-edge-rails-fiducials-for-pcb-assembly-order) y [taladros de utillaje](https://jlcpcb.com/help/article/how-to-add-tooling-holes-for-pcb-assembly-order) en el material auxiliar. Pedir perfil por fresado compatible con la circunferencia. Revisar ubicación de pestañas y huellas tras separar, en especial junto al USB, J3 y el micrófono. Evitar cualquier nuevo taladro en el disco útil.
4. Acordar acabado plano apto para los pads finos, por ejemplo ENIG, y comprobar que el proceso admite la plantilla superior del ZIP. Revisar las dos máscaras, ambas serigrafías, las seis capas de cobre, una pasta superior, el contorno y los dos archivos de taladro. Son 14 archivos. Confirmar disponibilidad de cada código de la BOM y tratamiento de los cuatro anclajes pasantes de J2.
5. Solicitar [Confirm Parts Placement](https://jlcpcb.com/help/article/how-to-check-and-confirm-parts-placement-before-assembly) y revisar el archivo de colocación del fabricante. JLCPCB indica que puede confirmarse automáticamente al vencer el plazo de 72 h. Revisar a tiempo y pedir modificación si hay una desviación. La coincidencia entre CPL y KiCad por sí sola no comprueba el origen de la librería de la máquina.

**Antes de aprobar la primera tirada** usar el [PDF de colocación y pin 1](Codol_A2_JLCPCB_Placement_Review.pdf) con la vista superior del fabricante. Activar **Confirm Production File** y **Confirm Parts Placement** con revisión manual sin aprobación automática si está disponible. Pedir la entrega de discos separados y sin raíles. El disco útil debe medir Ø60 mm aunque el fabricante añada un marco de proceso. Si la cotización muestra 70 × 70 mm o un taladro mínimo de 0,30 mm, pedir aclaración antes de aceptar. La vía de trazado usa taladro de 0,20 mm y corona de diámetro exterior 0,45 mm. El acabado superficial no sustituye al tratamiento de vías bajo pad.

## 2. Taladros y soldadura de fábrica

**Punto crítico para la revisión de producción.** En `Codol-PTH.drl`, T1 es `ViaDrill` de 0,20 mm con 242 vías de trazado y **T2 es `ComponentDrill` de 0,20 mm con 21 perforaciones térmicas**. La coincidencia de diámetro no asegura el mismo tratamiento. Las de T2 están en los pads de masa expuestos, bajo las piezas. Pedir confirmación expresa de [POFV](https://jlcpcb.com/help/article/via-in-pad-pofv-guide) para las 21, con relleno de resina, planarizado y recubrimiento continuo de cobre soldable. Verificar que se incluyen aunque se importen como taladros de componente. No aceptar agujeros abiertos o solo cubiertos con máscara en esos pads.

| Pad térmico | Taladros T2 | Identificación por coordenadas del archivo |
|---|---:|---|
| U1.41 | 12 | Grupo en X 27,1–29,9 e Y 41,64–44,44 |
| U2.17 | 4 | X 44,32 y 45,48, con Y 12,12 y 13,28 |
| U3.11 | 4 | X 17,425 y 18,575, con Y 8,05 y 9,95 |
| U7.17 | 1 | (9,80, 22,50) |

En el mismo archivo, **T3 identifica cuatro ranuras metalizadas** de la carcasa de J2 a GND. Mantenerlas abiertas para las patas. Las dos de 0,60 × 1,70 mm se centran en X 25,68 y 34,32, Y 6,78. Las dos de 0,60 × 1,40 están en las mismas X, Y 2,60. Son ranuras G85. No convertirlas en simples pares de taladros. No llevan apertura de pasta específica. Confirmar soldadura pasante de los cuatro anclajes antes de aceptar la placa.

El archivo `Codol-NPTH.drl` contiene **tres agujeros sin metalizar**. Dos son centradores USB de Ø0,65 mm en (27,11, 6,28) y (32,89, 6,28). El tercero es el puerto acústico de Ø0,50 mm de MK1 en (9,292, 46,72). Los tres deben quedar libres.

**J2 requiere aprobación de solape y pasta.** Frente al [plano del USB4105-GF-A](https://gct.co/files/drawings/usb4105.pdf), A2 acorta 0,09 mm el extremo próximo a los centradores de los pads externos 1, 2, 11 y 12. Su cobre y pasta son de 0,60 × 1,06 mm. El espacio nominal de esos pads al taladro pasa a 0,265 mm. Los ocho centrales conservan 0,30 × 1,15 mm. Revisar tolerancias, inserción, mojado de las patillas, centrado y encaje en el borde circular con GCT y el montador. Comprobar la altura de pestañas y soldaduras en el dorso frente al aislamiento del pack.

## 3. Orientación y control de reflujo

| Referencias | Vista superior que debe confirmar el montador |
|---|---|
| U1 | ESP32-S3-WROOM-1U-N8R8 con conector para antena externa hacia la zona superior derecha del módulo. Pin 1 arriba a la izquierda. |
| U2–U9 y U11 | Pin 1 en la parte superior de la fila izquierda. U3 es TPS63001DRCR de 3 × 3 mm. U7 es MAX98357AETE+T de 16 terminales con pad central a masa. No existe U10 en A2. |
| Q1–Q4 | Pin 1 arriba a la izquierda, drenador a la derecha. Q1 es AO3400A. Q2–Q4 son BSS138. |
| MK1 | Centro (10, 46,72). Pin 1 WS18 arriba a la derecha en (11,364, 47,62). El puerto inferior está desplazado 0,708 mm a la izquierda del centro. |
| J1 | Centro (30, 17,75), boca hacia USB, pin 1 LEDA a la izquierda y pin 40 GND a la derecha. |
| J2 | Centro (30, 3,675), boca hacia el borde inferior, pad 1 SMD a la izquierda. |
| D1 y D2 | D1 a 180° con pad 1 UDM a la derecha. D2 a 0° con pad 1 UDP a la izquierda. Sus pads 1 se miran entre sí. |
| L1 y C5 | L1 a 270° equivale a −90° en KiCad. C5 a 180°. Ambas piezas carecen de polaridad. |

Usar un perfil común aprobado para la pasta y los componentes sensibles. Revisar el [ESP32-S3-WROOM-1U, §§4 y 12](https://documentation.espressif.com/esp32-s3-wroom-1_wroom-1u_datasheet_en.pdf) y el [T5848, tabla 9 y §§9–10](https://invensense.tdk.com/wp-content/uploads/2024/04/DS-000479-T5848-Datasheet-v1.0.pdf). Conservar las cuatro aperturas de pasta anulares segmentadas del micrófono, sin invadir el puerto. Manipular MK1 por la tapa. Evitar succión, soplado, agua en el puerto y limpieza ultrasónica. Inspeccionar puentes, falta de soldadura y desplazamientos con aumento. Solicitar radiografía en las uniones ocultas y revisar los vacíos en pads térmicos y el sellado del micrófono.

## 4. Cableado manual

**Retirar USB, simulador y cualquier otra alimentación.** Comprobar ausencia de tensión antes de soldar. Usar soporte estable, protección ocular, estación con control de temperatura, protección ESD y [extracción localizada de humos](https://www.hse.gov.uk/pubns/indg249.pdf). Evitar transmitir esfuerzos a los pads de superficie. No soldar sobre una celda ni manipular cables energizados.

1. Preparar mazos aislados, identificar ambos extremos y comprobar continuidad. Pelar solo lo necesario, estañar ligeramente hilo y pad por separado, sujetar el conductor sobre el pad y refundir brevemente. Mantener inmóvil hasta solidificar. Inspeccionar con aumento y eliminar cualquier hilo suelto. Añadir retención mecánica sobre el aislamiento, lejos de pistas de radio, puerto acústico, flex y zonas de expansión.
2. **J3, solo mazo de banco sin tensión.** Tres pads verticales de 2,0 × 1,7 mm a paso de 2,5 mm. Desde arriba hacia USB van **1 BAT+, 2 NTC, 3 GND**. Comprobar continuidad hacia TP5, U2.1 y TP1 respectivamente. Verificar la polaridad del extremo remoto con instrumento antes de unirlo al simulador. J3 carece de llave mecánica. Mantener el pack real desconectado.
3. **J4, salida diferencial.** Dos pads de 1,7 × 2,2 mm a paso de 2,4 mm. Izquierda 1 SPKP y derecha 2 SPKN. Preparar dos hilos y usar primero una carga de prueba adecuada para clase D. Ninguna salida se conecta a masa, incluida la pinza de un osciloscopio. Usar sonda diferencial. Montar después el altavoz comprobado de 8 Ω, respetando sus 0,8 W nominales y 1 W máximo.
4. **SW1, pulsador externo normalmente abierto.** Dos pads de 1,1 × 1,5 mm con 3,8 mm entre centros. Izquierda 1 KEY y derecha 2 V33. El cierre aplica 3,3 V a GPIO46. Conectar por dos hilos a un pulsador sujeto a la carcasa. Comprobar que está abierto en reposo y dejarlo suelto al arrancar o programar, ya que GPIO46 participa en el modo de inicio.
5. **JP1 y JP2.** Dejar ambos sin estaño entre sus dos mitades. JP1 enlaza CHG_OFF con CHG_SINK y permite al supervisor gobernar la carga. JP2 enlaza SEL_500 con SYS para pasar de USB100 a USB500. Solo para los ensayos previstos, con la placa desenergizada, formar un puente pequeño en el par correspondiente, inspeccionarlo y medir continuidad. Para volver al estado inicial retirar el puente con malla, comprobar la separación y repetir la prueba de inhibición. No puentear CE directamente a masa.

## 5. Recepción y cierre

- Antes de alimentar, comprobar que GND, VBUS, BAT, SYS, V33, V18 y VLCD no están en corto, teniendo en cuenta la carga de los condensadores. Confirmar las cuatro soldaduras de carcasa USB, los dos CC de 5,1 kΩ a masa y la separación de D+ y D−. Documentar la placa por ambas caras.
- Empezar sin pantalla ni altavoz y con ambos puentes abiertos. Seguir el [protocolo de banco](../potencia/BANCO.md) con fuente limitada y simulador de batería que pueda absorber corriente. TP1 es GND, TP2 V33, TP3 V18, TP4 SYS, TP5 BAT, TP6 EN, TP7 BOOT, TP8 MIC_IRQ, TP9 VLCD y TP10 TEMP_OK. Registrar las corrientes, la inhibición de carga y la ventana térmica. El arranque del sistema completo solo con 100 mA de USB no está garantizado.
- Apagar antes de conectar el flex. [J1 FH12A-40S-0.5SH(55)](https://www.hirose.com/en/product/p/CL0586-0557-8-55) es de **contacto superior**, paso 0,50 mm y espesor de inserción nominal de 0,30 mm. Comparar la [plantilla a escala](../pantalla/J1_plantilla_1a1.pdf) y los [40 contactos](../pantalla/J1_40_contactos.csv) con una muestra real. Abrir la pestaña, presentar el flex recto con los contactos expuestos hacia arriba y pin 1 a la izquierda, insertar hasta el tope sin forzar y cerrar uniformemente. Si la cara conductora o la numeración no coinciden al plegar, detener el montaje.
- Instalar la antena externa compatible con el conector de U1 antes de activar la radio. Comprobar el asiento del coaxial y la holgura en altura. Probar la [geometría de la carcasa](../mecanica/MECANICA.md) con galga inerte, comprobar el paso del flex sobre USB, enchufar el cable en ambas orientaciones y revisar el puerto acústico tras cerrar. No comprimir una batería para corregir interferencias.

**Criterio de aceptación de la primera unidad.** Archivar el archivo de colocación aprobado, confirmación de las 21 vías rellenas, revisión del conector modificado, inspección de soldaduras y registros del banco. Cualquier fallo de polaridad, contacto, calentamiento, temporización o inhibición deja la unidad fuera de uso con batería hasta resolverlo.
