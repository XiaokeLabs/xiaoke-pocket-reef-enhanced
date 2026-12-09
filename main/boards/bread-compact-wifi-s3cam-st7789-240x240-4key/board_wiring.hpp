#pragma once
#include "driver/i2c_master.h"
#include "driver/i2s_std.h"
#include "esp_camera.h"

namespace board_wiring {
inline constexpr auto sensor_bus = I2C_NUM_0;
inline constexpr auto sensor_sda = GPIO_NUM_4;
inline constexpr auto sensor_scl = GPIO_NUM_5;

inline void configureAudio(i2s_std_gpio_config_t& pins) {
    pins.mclk = I2S_GPIO_UNUSED;
    pins.bclk = GPIO_NUM_2;
    pins.ws = GPIO_NUM_1;
    pins.din = GPIO_NUM_42;
    pins.dout = GPIO_NUM_41;
}

inline void configureCamera(camera_config_t& cfg) {
    cfg.pin_pwdn = -1;
    cfg.pin_reset = -1;
    cfg.pin_xclk = 15;
    // SCCB reuses the I2C bus that the sensor task already initialized.
    cfg.pin_sccb_sda = -1;
    cfg.pin_sccb_scl = -1;
    cfg.sccb_i2c_port = sensor_bus;
    cfg.pin_d0 = 11;
    cfg.pin_d1 = 9;
    cfg.pin_d2 = 8;
    cfg.pin_d3 = 10;
    cfg.pin_d4 = 12;
    cfg.pin_d5 = 18;
    cfg.pin_d6 = 17;
    cfg.pin_d7 = 16;
    cfg.pin_vsync = 6;
    cfg.pin_href = 7;
    cfg.pin_pclk = 13;
    cfg.xclk_freq_hz = 10000000;
    cfg.ledc_timer = LEDC_TIMER_0;
    cfg.ledc_channel = LEDC_CHANNEL_0;
}
}
