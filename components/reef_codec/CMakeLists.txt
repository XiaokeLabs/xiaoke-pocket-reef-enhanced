idf_component_register(
    SRCS esp_codec_dev.c esp_codec_dev_if.c esp_codec_dev_vol.c audio_codec_sw_vol.c codec_dev_mirror.c
         platform/esp_codec_dev_os.c platform/audio_codec_data_i2s.c platform/audio_codec_ctrl_i2c.c platform/audio_codec_gpio.c
         device/common/codec_ref_mgr.c device/es8311/es8311.c device/es7210/es7210.c
    INCLUDE_DIRS include interface device/include
    PRIV_INCLUDE_DIRS device/priv_include
    REQUIRES esp_driver_i2s esp_driver_gpio esp_driver_i2c
    PRIV_REQUIRES esp_timer esp_ringbuf)
