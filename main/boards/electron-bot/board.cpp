// SPDX-License-Identifier: MIT
#include "audio_stream.hpp"
#include "esp_lcd_gc9a01.h"

namespace reef_board {
namespace {
const Hardware config{
    .display={
        .host=SPI3_HOST, .create=esp_lcd_new_panel_gc9a01,
        .sclk=11, .mosi=10, .cs=12, .dc=13, .reset=9, .backlight=46,
        .mode=0, .hz=40000000, .x_gap=0, .y_gap=0,
        .mirror_x=false, .mirror_y=true, .swap_xy=false, .invert=true, .bgr=true, .backlight_active_low=false, .round=true
    },
    .keys={.primary=0, .up=-1, .down=-1, .back=-1, .exit=0, .primary_alias=-1},
    .audio={
        .codec=AudioCodec::I2sSimplex,
        .bclk=18, .ws=8, .dout=17, .din=41, .mic_bclk=42, .mic_ws=40,
    },
    .open_audio=openRawAudio,
};
}
const Hardware& hardware() { return config; }
}
