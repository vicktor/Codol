set(core "../../firmware/main")
idf_component_register(SRCS "main.c" "display_box.c" "audio_box.c"
    "${core}/face.c" "${core}/kws.c" "${core}/vad.c" "${core}/voice.c" "${core}/viseme.c"
    INCLUDE_DIRS "." "${core}"
    REQUIRES esp_driver_i2c esp_driver_gpio esp_driver_ledc esp_driver_i2s esp_driver_spi
             esp_timer esp_lcd esp_psram nvs_flash esp_wifi esp_netif esp_event
             esp_http_client mbedtls lwip)
