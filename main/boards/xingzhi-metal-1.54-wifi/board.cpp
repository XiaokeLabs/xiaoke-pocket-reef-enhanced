// SPDX-License-Identifier: MIT
#include "audio_stream.hpp"

namespace reef_board {
namespace {
const Hardware config{
    .display={
        .host=SPI3_HOST, .create=esp_lcd_new_panel_st7789,
        .sclk=9, .mosi=10, .cs=14, .dc=8, .reset=18, .backlight=13,
        .mode=3, .hz=80000000, .x_gap=0, .y_gap=0,
        .mirror_x=false, .mirror_y=false, .swap_xy=false, .invert=true, .bgr=false, .backlight_active_low=false, .round=false
    },
    .keys={.primary=0, .up=-1, .down=-1, .back=-1, .exit=0, .primary_alias=-1},
    .touch={.sda=41, .scl=42, .reset=-1, .interrupt=-1, .address=21, .clock_hz=100000, .swap_xy=false, .mirror_x=false, .mirror_y=false},
    .power={{.pin=48, .high=true}},
    .audio={
        .codec=AudioCodec::Es8311,
        .sda=41, .scl=42, .i2c_port=0, .mclk=5, .bclk=6, .ws=4,
        .dout=15, .din=17, .pa=21, .address=48, .use_mclk=true, .pa_inverted=false,
    },
    .open_audio=openCodecAudio,
};
}
const Hardware& hardware() { return config; }
}
