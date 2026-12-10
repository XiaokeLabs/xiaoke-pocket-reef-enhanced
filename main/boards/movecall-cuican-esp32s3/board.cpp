// SPDX-License-Identifier: MIT
#include "audio_stream.hpp"
#include "esp_lcd_gc9a01.h"

namespace reef_board {
namespace {
const Hardware config{
    .display={
        .host=SPI3_HOST, .create=esp_lcd_new_panel_gc9a01,
        .sclk=12, .mosi=10, .cs=13, .dc=14, .reset=11, .backlight=16,
        .mode=0, .hz=40000000, .x_gap=0, .y_gap=0,
        .mirror_x=true, .mirror_y=false, .swap_xy=false, .invert=true, .bgr=true, .backlight_active_low=false, .round=true
    },
    .keys={.primary=0, .up=-1, .down=-1, .back=-1, .exit=0, .primary_alias=-1},
    .audio={
        .codec=AudioCodec::Es8311,
        .sda=6, .scl=7, .mclk=45, .bclk=39, .ws=41, .dout=42,
        .din=40, .pa=17,
    },
    .open_audio=openCodecAudio,
};
}
const Hardware& hardware() { return config; }
}
