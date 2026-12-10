// SPDX-License-Identifier: MIT
#include "audio_stream.hpp"
#include "esp_lcd_gc9a01.h"

namespace reef_board {
namespace {
const Hardware config{
    .display={
        .host=SPI3_HOST, .create=esp_lcd_new_panel_gc9a01,
        .sclk=4, .mosi=2, .cs=5, .dc=47, .reset=38, .backlight=42,
        .mode=0, .hz=40000000, .x_gap=0, .y_gap=0,
        .mirror_x=true, .mirror_y=false, .swap_xy=false, .invert=true, .bgr=true, .backlight_active_low=true, .round=true
    },
    .keys={.primary=0, .up=-1, .down=-1, .back=-1, .exit=0, .primary_alias=-1},
    .touch={.sda=11, .scl=7, .reset=6, .interrupt=12},
    .power={{.pin=3, .high=true}},
    .audio={
        .codec=AudioCodec::Es8311,
        .sda=15, .scl=14, .i2c_port=0, .mclk=16, .bclk=9, .ws=45,
        .dout=8, .din=10, .pa=46, .address=48, .use_mclk=true, .pa_inverted=false,
    },
    .open_audio=openCodecAudio,
};
}
const Hardware& hardware() { return config; }
}
