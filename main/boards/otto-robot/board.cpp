// SPDX-License-Identifier: MIT
#include "audio_stream.hpp"
#include "camera_meter.hpp"
#include "driver/gpio.h"
#include "esp_rom_sys.h"

namespace reef_board {
namespace {
const Hardware withoutCamera{
    .display={
        .host=SPI3_HOST, .create=esp_lcd_new_panel_st7789,
        .sclk=9, .mosi=10, .cs=12, .dc=46, .reset=11, .backlight=3,
        .mode=3, .hz=40000000, .x_gap=0, .y_gap=0,
        .mirror_x=false, .mirror_y=false, .swap_xy=false, .invert=true, .bgr=false, .backlight_active_low=false, .round=false
    },
    .keys={.primary=0, .up=-1, .down=-1, .back=-1, .exit=0, .primary_alias=-1},
    .audio={
        .codec=AudioCodec::I2sSimplex,
        .bclk=15, .ws=16, .dout=7, .din=6, .mic_bclk=5, .mic_ws=4,
    },
    .open_audio=openRawAudio,
};
const Hardware withCamera{
    .display={
        .host=SPI3_HOST, .create=esp_lcd_new_panel_st7789,
        .sclk=48, .mosi=45, .cs=-1, .dc=47, .reset=1, .backlight=38,
        .mode=3, .hz=40000000, .x_gap=0, .y_gap=0,
        .mirror_x=false, .mirror_y=false, .swap_xy=false, .invert=true, .bgr=false, .backlight_active_low=false, .round=false
    },
    .keys={.primary=0, .exit=0},
    .audio={.codec=AudioCodec::I2sDuplex, .bclk=42, .ws=40, .dout=39, .din=41},
    .camera={
        .bus={.sda=15, .scl=16, .port=0},
        .pwdn=-1, .reset=-1, .xclk=3, .pclk=10, .vsync=17, .href=18,
        .data={12,14,21,13,11,9,46,8}, .clock_hz=16000000, .mirror=true, .flip=true,
        .start=camera_meter::start, .sample=camera_meter::sample, .stop=camera_meter::stop
    },
    .open_audio=openRawAudio,
};

const Hardware& detectHardware() {
    // The camera PCB has external pull-ups on both SCCB wires. Sample before
    // those pins are claimed by the camera or the other PCB's speaker clocks.
    gpio_config_t detect{};
    detect.pin_bit_mask=(1ULL<<15)|(1ULL<<16);
    detect.mode=GPIO_MODE_INPUT;
    detect.pull_down_en=GPIO_PULLDOWN_ENABLE;
    ESP_ERROR_CHECK(gpio_config(&detect));
    esp_rom_delay_us(5000);
    for(int i=0;i<8;++i) {
        if(!gpio_get_level(GPIO_NUM_15) || !gpio_get_level(GPIO_NUM_16)) return withoutCamera;
        if(i<7) esp_rom_delay_us(1000);
    }
    return withCamera;
}
}
const Hardware& hardware() {
    static const Hardware& selected=detectHardware();
    return selected;
}
}
