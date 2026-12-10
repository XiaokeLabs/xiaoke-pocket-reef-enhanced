// SPDX-License-Identifier: MIT
#include "audio_stream.hpp"

namespace reef_board {
namespace {
const Hardware config{
    .display={
        .host=SPI3_HOST, .create=esp_lcd_new_panel_st7789,
        .sclk=38, .mosi=39, .cs=21, .dc=45, .reset=40, .backlight=46,
        .mode=3, .hz=40000000, .x_gap=0, .y_gap=0,
        .mirror_x=false, .mirror_y=false, .swap_xy=false, .invert=true, .bgr=false, .backlight_active_low=false, .round=false
    },
    .keys={.primary=5, .up=4, .down=0, .back=-1, .exit=0, .primary_alias=-1},
    .touch={.sda=42, .scl=41, .reset=47, .interrupt=48, .address=21, .clock_hz=100000, .swap_xy=false, .mirror_x=false, .mirror_y=false},
    .power={{.pin=2, .high=true}},
    .audio={
        .codec=AudioCodec::Es8311,
        .sda=42, .scl=41, .mclk=8, .bclk=9, .ws=10, .dout=12,
        .din=11, .pa=7, .address=48, .input_address=128, .input_slots=4, .input_gain=30,
    },
    .open_audio=openCodecAudio,
};
}
const Hardware& hardware() { return config; }
}
