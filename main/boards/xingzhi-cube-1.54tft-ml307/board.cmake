list(APPEND BOARD_SRCS "boards/common/ml307_network.cpp" "boards/common/modem_backend.cpp")
list(APPEND BOARD_REQUIRES esp_driver_uart)
list(APPEND BOARD_REQUIRES esp_psram)
