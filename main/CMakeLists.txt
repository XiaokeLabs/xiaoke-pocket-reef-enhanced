idf_build_get_property(board XIAOKE_BOARD)
idf_component_register(SRCS "main.cpp" "environment.cpp" "audio.cpp" "sensors.cpp" "boards/${board}/board.cpp" "../xiaoke/build_identity.cc"
    EMBED_TXTFILES "setup.html" "weather_places.tsv"
    INCLUDE_DIRS "." "boards" "../xiaoke"
    REQUIRES esp_lcd esp_driver_gpio esp_driver_spi esp_driver_i2c esp_driver_i2s esp_psram esp_timer esp_wifi
             esp_event esp_netif esp_http_client esp_http_server nvs_flash mbedtls lwip cjson ov2640)
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE XIAOKE_APP_ID="xiaoke-reef-band" XIAOKE_BUILD_BOARD="${board}"
                               REEF_PANEL_WIDTH=240 REEF_PANEL_HEIGHT=240 REEF_BUTTON_PANEL=1)
endif()
