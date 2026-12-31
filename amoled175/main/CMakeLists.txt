set(core "../../firmware/main")
idf_component_register(SRCS "main.c" "os175.c" "report02.c" "link175.c" "companion175.c" "sky175.c" "keypad175.c" "ota175.c" "portal175.c" "portal_screen.c" "lift175.c" "gravity175.c" "motion175.c" "qmi175.c" "panel175.c" "refresh175.c" "audio175.c" "power175.c" "wake175.c" "settings175.c"
    "${core}/face.c" "${core}/kws.c" "${core}/vad.c" "${core}/voice.c" "${core}/viseme.c"
    EMBED_FILES "../web/index.html" "../web/pelusa.png"
    INCLUDE_DIRS "." "${core}"
    REQUIRES esp_driver_tsens spi_flash bt app_update bootloader_support esp_app_format esp_http_server json mdns esp_system esp_hw_support
             esp_driver_i2c esp_driver_gpio esp_driver_i2s esp_driver_spi esp_rom esp_partition
             esp_timer esp_lcd esp_psram nvs_flash esp_wifi esp_netif esp_event
             esp_http_client mbedtls lwip)
target_compile_definitions(${COMPONENT_LIB} PRIVATE CODOL_COMPANION=1 CODOL_KWS_EMBEDDED=1 CODOL_RUNTIME_VOICE=1)

if(DEFINED CODOL_LIFT AND NOT CODOL_LIFT)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE CODOL_LIFT=0)
endif()
if(DEFINED CODOL_SYNC AND NOT CODOL_SYNC)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE CODOL_SYNC=0)
else()
    target_compile_definitions(${COMPONENT_LIB} PRIVATE CODOL_SYNC=1)
endif()
