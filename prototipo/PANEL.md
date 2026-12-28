# Pantalla de la 1.85C

El panel ST77916 tiene dos juegos de parámetros. La revisión de la placa de audio y la identificación del panel son independientes. Se lee el registro 04h a baja frecuencia antes de elegir los ajustes. Un valor desconocido detiene el arranque y deja un diagnóstico por USB.

| Registro 04h | Tabla | Registros |
|---|---|---:|
| 00 7F 7F 7F | panel_7f | 181 |
| 00 02 7F 7F | panel_02 | 184 |

Datos funcionales transcritos a [panel_data.h](main/panel_data.h) desde las tablas activas del [ejemplo de Waveshare](https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.85C/tree/eb7b13a699fe3a1b1a23b49efc459e8caca3bd81/ESP-IDF/ESP32-S3-Touch-LCD-1.85C-Test/main/LCD_Driver) de esa revisión. Cada registro codifica comando, longitud, milisegundos de espera y sus bytes de datos. Se han eliminado los campos de relleno y los valores comentados. El controlador y las funciones de inicialización de Waveshare quedan fuera del proyecto.

- panel_7f proviene de esp_lcd_st77916/esp_lcd_st77916.c, vendor_specific_init_default. Copyright 2023 Espressif Systems (Shanghai) CO LTD. [Apache-2.0](LICENSE-Apache-2.0.txt).
- panel_02 recoge los valores publicados por Waveshare en ST77916.c, vendor_specific_init_new.
- El programa envía los parámetros mediante esp_lcd de ESP-IDF. El orden de los datos RGB565 es primero el byte alto. Solo se enciende la luz después de la primera imagen completa.
