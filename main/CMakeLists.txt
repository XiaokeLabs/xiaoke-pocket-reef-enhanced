idf_build_get_property(board XIAOKE_BOARD)
set(BOARD_SRCS "boards/${board}/board.cpp" "boards/common/game_board.cpp" "boards/common/raw_audio.cpp")
set(BOARD_REQUIRES esp_lcd esp_lcd_gc9a01 esp_lcd_touch_cst816s esp_driver_gpio esp_driver_spi esp_driver_i2c esp_driver_i2s)
include("${CMAKE_CURRENT_LIST_DIR}/boards/${board}/board.cmake")
idf_component_register(SRCS "main.cpp" "environment.cpp" "audio.cpp" "sensors.cpp" "play_server.cpp" "qrcodegen.c" ${BOARD_SRCS} "../xiaoke/build_identity.cc"
    EMBED_FILES "${CMAKE_CURRENT_BINARY_DIR}/play.html.gz" "${CMAKE_CURRENT_BINARY_DIR}/places.bin"
    EMBED_TXTFILES "setup.html"
    INCLUDE_DIRS "." "boards" "boards/${board}" "boards/common" "../xiaoke"
    REQUIRES ${BOARD_REQUIRES} app_update esp_timer esp_wifi esp_event esp_netif esp_http_client esp_http_server nvs_flash mbedtls lwip cjson tcp_transport)
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    # The full canvas can be rendered concurrently on multicore targets.
    # Optimize its inner loops without changing floating point semantics.
    if(CONFIG_FREERTOS_NUMBER_OF_CORES GREATER 1)
        set_property(SOURCE main.cpp APPEND PROPERTY COMPILE_OPTIONS "-O2")
    endif()
    idf_build_get_property(reef_python PYTHON)
    set(play_page "${CMAKE_CURRENT_LIST_DIR}/play.html")
    set(play_packer "${CMAKE_CURRENT_LIST_DIR}/../scripts/pack_play.py")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${play_page}" "${play_packer}")
    execute_process(COMMAND "${reef_python}" "${play_packer}" "${play_page}" "${CMAKE_CURRENT_BINARY_DIR}/play.html.gz"
                    COMMAND_ERROR_IS_FATAL ANY)
    set(places "${CMAKE_CURRENT_LIST_DIR}/weather_places.tsv")
    set(place_packer "${CMAKE_CURRENT_LIST_DIR}/../scripts/pack_places.py")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${places}" "${place_packer}")
    execute_process(COMMAND "${reef_python}" "${place_packer}" "${places}" "${CMAKE_CURRENT_BINARY_DIR}/places.bin"
                    COMMAND_ERROR_IS_FATAL ANY)
    set(board_manifest "${CMAKE_CURRENT_LIST_DIR}/boards/${board}/board.json")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${board_manifest}")
    file(READ "${board_manifest}" profile)
    string(JSON width GET "${profile}" logical_canvas 0)
    string(JSON height GET "${profile}" logical_canvas 1)
    string(JSON exit_gpio GET "${profile}" exit_gpio)
    set(performers "${CMAKE_CURRENT_LIST_DIR}/performers.hpp")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${performers}")
    file(SHA256 "${performers}" performers_sha256)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE REEF_PERFORMERS_SHA256="${performers_sha256}")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE XIAOKE_APP_ID="xiaoke-reef-band" XIAOKE_BUILD_BOARD="${board}"
                               REEF_PANEL_WIDTH=${width} REEF_PANEL_HEIGHT=${height} XIAOKE_EXIT_GPIO=${exit_gpio})
endif()
