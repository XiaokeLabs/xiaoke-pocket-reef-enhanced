idf_build_get_property(board XIAOKE_BOARD)
idf_component_register(SRCS "main.cpp" "environment.cpp" "audio.cpp" "sensors.cpp" "boards/${board}/board.cpp" "../xiaoke/build_identity.cc"
    EMBED_TXTFILES "setup.html" "weather_places.tsv"
    INCLUDE_DIRS "." "boards" "boards/${board}" "../xiaoke"
    REQUIRES esp_lcd esp_driver_gpio esp_driver_spi esp_driver_i2c esp_driver_i2s esp_psram esp_timer esp_wifi
             esp_event esp_netif esp_http_client esp_http_server nvs_flash mbedtls lwip cjson ov2640)
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    set(board_manifest "${CMAKE_CURRENT_LIST_DIR}/boards/${board}/board.json")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${board_manifest}")
    file(READ "${board_manifest}" profile)
    string(JSON width GET "${profile}" logical_canvas 0)
    string(JSON height GET "${profile}" logical_canvas 1)
    string(JSON exit_gpio GET "${profile}" exit_gpio)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE XIAOKE_APP_ID="xiaoke-reef-band" XIAOKE_BUILD_BOARD="${board}"
                               REEF_PANEL_WIDTH=${width} REEF_PANEL_HEIGHT=${height} XIAOKE_EXIT_GPIO=${exit_gpio})
endif()
