// SPDX-License-Identifier: MIT
#include "audio_stream.hpp"

namespace reef_board {
namespace {
const Hardware config{
    .display={
        .host=SPI3_HOST, .create=esp_lcd_new_panel_st7789,
        .sclk=21, .mosi=47, .cs=44, .dc=43, .reset=-1, .backlight=46,
        .mode=0, .hz=40000000, .x_gap=0, .y_gap=0,
        .mirror_x=false, .mirror_y=false, .swap_xy=false, .invert=true, .bgr=false, .backlight_active_low=false, .round=false
    },
    .keys={.primary=0, .up=-1, .down=-1, .back=-1, .exit=0, .primary_alias=-1},
    .audio={
        .codec=AudioCodec::Es8311,
        .sda=4, .scl=5, .i2c_port=0, .mclk=45, .bclk=39, .ws=41,
        .dout=42, .din=40, .pa=46, .address=48, .use_mclk=true, .pa_inverted=false,
        .keep_pa=true,
    },
    .open_audio=openCodecAudio,
};
}
const Hardware& hardware() { return config; }
}
