// SPDX-License-Identifier: MIT
#include "audio_stream.hpp"

namespace reef_board {
namespace {
const Hardware config{
    .display={
        .host=SPI3_HOST, .create=esp_lcd_new_panel_st7789,
        .sclk=15, .mosi=4, .cs=-1, .dc=21, .reset=18, .backlight=22,
        .mode=2, .hz=40000000, .x_gap=0, .y_gap=0,
        .mirror_x=false, .mirror_y=false, .swap_xy=false, .invert=true, .bgr=false, .backlight_active_low=false, .round=false
    },
    .keys={.primary=19, .up=-1, .down=5, .back=0, .exit=0, .primary_alias=-1},
    .audio={
        .codec=AudioCodec::I2sSimplex,
        .bclk=14, .ws=27, .dout=33, .din=32, .mic_bclk=26, .mic_ws=25,
    },
    .open_audio=openRawAudio,
};
}
const Hardware& hardware() { return config; }
}
