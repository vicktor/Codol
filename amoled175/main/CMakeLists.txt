set(core "../../firmware/main")
idf_component_register(SRCS "main.c" "lift175.c" "gravity175.c" "motion175.c" "qmi175.c" "panel175.c" "audio175.c" "power175.c" "wake175.c" "settings175.c"
    "${core}/face.c" "${core}/kws.c" "${core}/vad.c" "${core}/voice.c" "${core}/viseme.c"
    INCLUDE_DIRS "." "${core}"
    REQUIRES esp_driver_i2c esp_driver_gpio esp_driver_i2s esp_driver_spi esp_rom esp_partition
             esp_timer esp_lcd esp_psram esp_hw_support nvs_flash esp_wifi esp_netif esp_event
             esp_http_client mbedtls lwip)
target_compile_definitions(${COMPONENT_LIB} PRIVATE CODOL_KWS_EMBEDDED=1 CODOL_RUNTIME_VOICE=1)

if(DEFINED CODOL_LIFT AND NOT CODOL_LIFT)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE CODOL_LIFT=0)
endif()
