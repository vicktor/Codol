idf_component_register(SRCS "main.c" "display.c" "audio.c" "face.c" "kws.c" "vad.c" "voice.c" "viseme.c"
    INCLUDE_DIRS "."
    REQUIRES esp_driver_i2c esp_driver_gpio esp_driver_ledc esp_driver_i2s esp_driver_spi
             esp_timer esp_lcd esp_pm esp_psram nvs_flash esp_wifi esp_netif esp_event
             esp_http_client mbedtls lwip)
