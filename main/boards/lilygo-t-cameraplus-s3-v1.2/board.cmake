list(APPEND BOARD_REQUIRES esp_psram)
list(APPEND BOARD_SRCS "boards/common/camera_meter.cpp")
list(APPEND BOARD_REQUIRES ov2640)
