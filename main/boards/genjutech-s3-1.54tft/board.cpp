// SPDX-License-Identifier: MIT
#include "audio_stream.hpp"

namespace reef_board {
namespace {
const Hardware config{
    .display={
        .host=SPI3_HOST, .create=esp_lcd_new_panel_st7789,
        .sclk=4, .mosi=3, .cs=6, .dc=5, .reset=7, .backlight=2,
        .mode=3, .hz=80000000, .x_gap=0, .y_gap=0,
        .mirror_x=false, .mirror_y=false, .swap_xy=false, .invert=true, .bgr=false, .backlight_active_low=false, .round=false
    },
    .keys={.primary=0, .up=42, .down=41, .back=-1, .exit=0, .primary_alias=-1},
    .audio={
        .codec=AudioCodec::Es8311,
        .sda=9, .scl=8, .i2c_port=0, .mclk=14, .bclk=13, .ws=11,
        .dout=10, .din=12, .pa=21, .address=48, .use_mclk=true, .pa_inverted=false,
        .keep_pa=true,
    },
    .open_audio=openCodecAudio,
};
}
const Hardware& hardware() { return config; }
}
