// SPDX-License-Identifier: MIT
#include "audio_stream.hpp"
#include "camera_meter.hpp"

namespace reef_board {
namespace {
esp_err_t panelBrightness(esp_lcd_panel_io_handle_t io) {
    constexpr uint8_t adaptive_off=0,maximum=0xff,manual_without_dimming=0x24;
    auto status=esp_lcd_panel_io_tx_param(io,0x55,&adaptive_off,1);
    if(status==ESP_OK) status=esp_lcd_panel_io_tx_param(io,0x51,&maximum,1);
    if(status==ESP_OK) status=esp_lcd_panel_io_tx_param(io,0x53,&manual_without_dimming,1);
    return status;
}
const Hardware config{
    .display={
        .host=SPI3_HOST, .create=esp_lcd_new_panel_st7789,
        .sclk=19, .mosi=20, .cs=45, .dc=47, .reset=21, .backlight=-1,
        .mode=0, .hz=20000000, .x_gap=0, .y_gap=80,
        .mirror_x=true, .mirror_y=true, .swap_xy=false, .invert=true, .bgr=false, .backlight_active_low=false, .round=false,
        .after_init=panelBrightness
    },
    .keys={.primary=0, .up=3, .down=46, .back=-1, .exit=0, .primary_alias=14},
    .audio={
        .codec=AudioCodec::I2sDuplex,
        .bclk=2, .ws=1, .dout=41, .din=42, .microphone_slot_mask=1,
    },
    .sensors={.sda=4, .scl=5, .port=0},
    .camera={
        .bus={.sda=4, .scl=5, .port=0},
        .pwdn=-1, .reset=-1, .xclk=15, .pclk=13, .vsync=6, .href=7,
        .data={11,9,8,10,12,18,17,16}, .clock_hz=10000000,
        .mirror=false, .flip=false,
        .start=camera_meter::start, .sample=camera_meter::sample, .stop=camera_meter::stop
    },
    .open_audio=openRawAudio,
};
}
const Hardware& hardware() { return config; }
}
