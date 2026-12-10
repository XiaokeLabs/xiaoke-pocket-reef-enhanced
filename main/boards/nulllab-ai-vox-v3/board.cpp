// SPDX-License-Identifier: MIT
#include "audio_stream.hpp"

namespace reef_board {
namespace {
const Hardware config{
    .display={
        .host=SPI3_HOST, .create=esp_lcd_new_panel_st7789,
        .sclk=17, .mosi=21, .cs=15, .dc=14, .reset=-1, .backlight=16,
        .mode=0, .hz=40000000, .x_gap=0, .y_gap=0,
        .mirror_x=false, .mirror_y=false, .swap_xy=false, .invert=true, .bgr=false, .backlight_active_low=false, .round=false
    },
    .keys={.primary=0, .up=46, .down=45, .back=-1, .exit=0, .primary_alias=-1},
    .audio={
        .codec=AudioCodec::Es8311,
        .sda=13, .scl=12, .mclk=11, .bclk=10, .ws=8, .dout=7,
        .din=9, .pa=-1, .mclk_multiple=128, .address=48, .input_gain=30, .use_mclk=true,
    },
    .open_audio=openCodecAudio,
};
}
const Hardware& hardware() { return config; }
}
