# Grayscale ESP32-S3 capture from espressif/esp32-camera 2.2.0.
idf_component_register(SRCS driver/esp_camera.c driver/cam_hal.c driver/sensor.c
    driver/sccb-ng.c sensors/ov2640.c sensors/ov3660.c target/esp32s3/ll_cam.c
    INCLUDE_DIRS driver/include
    PRIV_INCLUDE_DIRS driver/private_include sensors/private_include target/private_include
    REQUIRES esp_driver_ledc esp_hal_clock
    PRIV_REQUIRES esp_driver_gpio esp_driver_i2c esp_driver_dma esp_hal_cam esp_mm nvs_flash esp_timer esp_psram)
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE CONFIG_OV2640_SUPPORT=1 CONFIG_OV3660_SUPPORT=1
        CONFIG_CAMERA_DMA_BUFFER_SIZE_MAX=32768 CONFIG_CAMERA_TASK_STACK_SIZE=4096 CONFIG_CAMERA_CORE0=1
        CONFIG_CAMERA_JPEG_MODE_FRAME_SIZE_AUTO=1 CONFIG_SCCB_CLK_FREQ=100000 CONFIG_SCCB_HARDWARE_I2C_PORT0=1)
endif()
