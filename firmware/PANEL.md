# Panel y audio en el expansor de Còdol A2

[EastRising ER-TFT021-1](https://www.buydisplay.com/catalog/product/view/id/1987/s/480x480-round-ips-tft-lcd-display-2-1-inch-capacitive-touch-circle-screen/category/210/), circular IPS de 480 × 480, ST7701S, táctil FT3267, SPI de tres hilos para órdenes y RGB de 18 bits para imagen. Los contactos B0 y R0 se llevan a GND para los datos RGB565. El cable y el conector de contacto superior se deben comprobar con [la plantilla](../A2/pantalla/J1_plantilla_1a1.pdf) y [la tabla de 40 contactos](../A2/pantalla/J1_40_contactos.csv). No se ha ensayado una muestra.

**No habilitar el panel en una unidad sin caracterizar.** En la [ficha del módulo, páginas 6 a 8](https://www.buydisplay.com/download/manual/ER-TFT021_Datasheet.pdf) la alimentación VDD llega a 3,6 V pero VDDI tiene 3,3 V como máximo de funcionamiento. VDDI no figura como pin separado del flex. Hace falta conocer su conexión interna y la tolerancia admisible de las señales. La alimentación nominal de 3,3 V carece de margen si se aplica ese mismo límite al módulo. Si no se acredita el margen en todas las condiciones, revisar la alimentación y la traducción de niveles antes de conectar la pantalla.

## Interfaz

| Señal | Conexión A2 |
|---|---|
| SDA, SCL | GPIO2, GPIO1. U8 TCA9534 en 0x20, táctil en 0x38 como hipótesis de ensayo |
| U8 P0 a P3 | CS, reloj, datos y RESET del LCD |
| U8 P4 a P7 | RESET del táctil, AMP_EN, LCD_EN, IRQ táctil de entrada |
| Azul | GPIO10, 11, 12, 13, 14 de B1 a B5 |
| Verde | GPIO21, 47, 48, 45, 38, 39 de G0 a G5 |
| Rojo | GPIO40, 41, 42, 44, 43 de R1 a R5 |
| PCLK, DE, VSYNC, HSYNC | GPIO18, 8, 3, 9 |
| Luz | GPIO17 a Q1. PWM de 20 kHz, arranque 160/1024, R10 de 33 Ω |

[display.c](main/display.c) contiene el controlador y el acceso al amplificador. Todas las llamadas comparten una tarea. No llamar desde una interrupción. La inicialización precarga el registro de salida del [TCA9534](https://www.ti.com/lit/ds/symlink/tca9534.pdf) y mantiene su P7 de entrada. P5 se conserva al escribir órdenes al LCD. R11 eleva LCD_EN al arrancar antes de la intervención del firmware. El modo predeterminado apaga el panel al inicializar U8. El software por sí solo no impide un transitorio al enchufar.

## Comprobaciones de laboratorio

1. Empezar con J1 vacío según [el protocolo de banco](../A2/potencia/BANCO.md). Medir V33, TP9, LCD_EN, PWM, RESET y AMP_EN desde la aplicación de alimentación. Comprobar GPIO3, GPIO45 y los pulsos de UART sobre GPIO43 y 44 antes de que arranque la aplicación. Confirmar que no hay inyección a un periférico apagado.
2. Obtener del proveedor las temporizaciones exactas de la revisión, el programa OTP y la tabla de arranque. El modo de prueba supone OTP programada, 480 filas y formato de entrada RGB666. Envía órdenes de nueve bits y usa [esp_lcd RGB de ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/v5.4.2/esp32s3/api-reference/peripherals/lcd/rgb_lcd.html) a 16 MHz, sincronismo/porche posterior/anterior de 10/20/10 píxeles y 2/12/2 líneas. Son valores provisionales. No escribe parámetros analógicos de polarización o gamma sin datos del fabricante. Puede no dar imagen si el panel necesita otra secuencia.
3. Sólo después de aprobar alimentación, flex y secuencia, comprobar en placa fría la orientación de la cola y cerrar J1. Probar patrones sólidos y transición entre estados. Medir corriente instantánea y media de la luz con SYS máximo y mínimo. Respetar los límites del módulo incluso durante el pulso. Verificar polaridad del reloj, colores, estabilidad de PSRAM, desgarro, pérdida de sincronía, temperatura y apagado en reposo.
4. El táctil se consulta sólo con la pantalla activa. Verificar [FT3267](https://www.buydisplay.com/download/ic/FT3267.pdf), dirección, datos desde el registro 0x02, orientación, rebotes y reinicios. Probar arranques repetidos con micrófono activo y medir las discontinuidades. El panel no despierta el equipo cuando se ha desconectado VLCD.
