// SPDX-License-Identifier: MIT
#include "audio_stream.hpp"

namespace reef_board {
namespace {
const Hardware config{
    .display={
        .host=SPI3_HOST, .create=esp_lcd_new_panel_st7789,
        .sclk=12, .mosi=11, .cs=-1, .dc=47, .reset=48, .backlight=38,
        .mode=2, .hz=40000000, .x_gap=0, .y_gap=0,
        .mirror_x=false, .mirror_y=false, .swap_xy=false, .invert=true, .bgr=false, .backlight_active_low=false, .round=false
    },
    .keys={.primary=21, .up=-1, .down=40, .back=0, .exit=0, .primary_alias=-1},
    .audio={
        .codec=AudioCodec::I2sSimplex,
        .bclk=15, .ws=16, .dout=7, .din=6, .mic_bclk=5, .mic_ws=4,
    },
    .open_audio=openRawAudio,
};
}
const Hardware& hardware() { return config; }
}
