// SPDX-License-Identifier: MIT
#include "audio_stream.hpp"

namespace reef_board {
namespace {
const Hardware config{
    .display={
        .host=SPI2_HOST, .create=esp_lcd_new_panel_st7789,
        .sclk=39, .mosi=40, .cs=41, .dc=38, .reset=-1, .backlight=42,
        .mode=0, .hz=80000000, .x_gap=0, .y_gap=0,
        .mirror_x=false, .mirror_y=false, .swap_xy=false, .invert=true, .bgr=false, .backlight_active_low=false, .round=false
    },
    .keys={.primary=4, .up=3, .down=0, .back=-1, .exit=4, .primary_alias=-1},
    .power={{.pin=2, .high=true}},
    .audio={
        .codec=AudioCodec::Es8311,
        .sda=11, .scl=12, .i2c_port=0, .mclk=-1, .bclk=5, .ws=10,
        .dout=9, .din=6, .pa=-1, .address=48, .use_mclk=false, .pa_inverted=false,
    },
    .open_audio=openCodecAudio,
};
}
const Hardware& hardware() { return config; }
}
