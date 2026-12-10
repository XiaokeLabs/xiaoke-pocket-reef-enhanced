// SPDX-License-Identifier: MIT
#include "audio_stream.hpp"

namespace reef_board {
namespace {
const Hardware config{
    .display={
        .host=SPI3_HOST, .create=esp_lcd_new_panel_st7789,
        .sclk=8, .mosi=17, .cs=-1, .dc=15, .reset=16, .backlight=7,
        .mode=3, .hz=40000000, .x_gap=80, .y_gap=0,
        .mirror_x=false, .mirror_y=true, .swap_xy=true, .invert=true, .bgr=false, .backlight_active_low=false, .round=false
    },
    .keys={.primary=0, .up=47, .down=46, .back=-1, .exit=0, .primary_alias=-1},
    .audio={
        .codec=AudioCodec::I2sSimplex,
        .bclk=5, .ws=6, .dout=4, .din=18, .mic_bclk=10, .mic_ws=9,
    },
    .open_audio=openRawAudio,
};
}
const Hardware& hardware() { return config; }
}
