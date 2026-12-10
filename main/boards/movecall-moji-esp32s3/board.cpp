// SPDX-License-Identifier: MIT
#include "audio_stream.hpp"
#include "esp_lcd_gc9a01.h"

namespace reef_board {
namespace {
const Hardware config{
    .display={
        .host=SPI3_HOST, .create=esp_lcd_new_panel_gc9a01,
        .sclk=16, .mosi=17, .cs=15, .dc=7, .reset=18, .backlight=3,
        .mode=0, .hz=40000000, .x_gap=0, .y_gap=0,
        .mirror_x=true, .mirror_y=false, .swap_xy=false, .invert=true, .bgr=true, .backlight_active_low=false, .round=true
    },
    .keys={.primary=0, .up=-1, .down=-1, .back=-1, .exit=0, .primary_alias=-1},
    .audio={
        .codec=AudioCodec::Es8311,
        .sda=5, .scl=4, .mclk=6, .bclk=14, .ws=12, .dout=11,
        .din=13, .pa=9,
    },
    .open_audio=openCodecAudio,
};
}
const Hardware& hardware() { return config; }
}
