// SPDX-License-Identifier: MIT
#include "audio_stream.hpp"

namespace reef_board {
namespace {
const Hardware config{
    .display={
        .host=SPI2_HOST, .create=esp_lcd_new_panel_st7789,
        .sclk=1, .mosi=2, .cs=11, .dc=3, .reset=4, .backlight=6,
        .mode=0, .hz=24000000, .x_gap=0, .y_gap=0,
        .mirror_x=false, .mirror_y=false, .swap_xy=false, .invert=true, .bgr=false, .backlight_active_low=false, .round=false
    },
    .keys={.primary=9, .up=-1, .down=18, .back=-1, .exit=9, .primary_alias=-1},
    .touch={.sda=8, .scl=7, .reset=-1, .interrupt=5, .address=21, .clock_hz=100000, .swap_xy=false, .mirror_x=false, .mirror_y=false},
    .audio={
        .codec=AudioCodec::Es8311,
        .sda=8, .scl=7, .mclk=19, .bclk=20, .ws=22, .dout=23,
        .din=21, .pa=15, .address=48, .input_address=128, .input_slots=4, .input_gain=30,
    },
    .open_audio=openCodecAudio,
};
}
const Hardware& hardware() { return config; }
}
