// SPDX-License-Identifier: MIT
#include "audio_stream.hpp"

namespace reef_board {
namespace {
const Hardware config{
    .display={
        .host=SPI3_HOST, .create=esp_lcd_new_panel_st7789,
        .sclk=14, .mosi=15, .cs=13, .dc=10, .reset=16, .backlight=21,
        .mode=0, .hz=40000000, .x_gap=0, .y_gap=0,
        .mirror_x=false, .mirror_y=false, .swap_xy=false, .invert=true, .bgr=false, .backlight_active_low=false, .round=false
    },
    .keys={.primary=0, .up=40, .down=39, .back=-1, .exit=0, .primary_alias=-1},
    .audio={
        .codec=AudioCodec::Es8311,
        .sda=7, .scl=6, .mclk=5, .bclk=4, .ws=2, .dout=1,
        .din=3, .pa=8,
    },
    .open_audio=openCodecAudio,
};
}
const Hardware& hardware() { return config; }
}
