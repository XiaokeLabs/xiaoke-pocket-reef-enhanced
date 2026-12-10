// SPDX-License-Identifier: MIT
#include "audio_stream.hpp"
#include "network_backend.hpp"

namespace reef_board {
namespace {
const Hardware config{
    .display={
        .host=SPI3_HOST, .create=esp_lcd_new_panel_st7789,
        .sclk=42, .mosi=41, .cs=21, .dc=40, .reset=45, .backlight=20,
        .mode=3, .hz=80000000, .x_gap=0, .y_gap=0,
        .mirror_x=false, .mirror_y=false, .swap_xy=false, .invert=true, .bgr=false, .backlight_active_low=false, .round=false
    },
    .keys={.primary=0, .up=10, .down=39, .back=-1, .exit=0, .primary_alias=-1},
    .power={{.pin=2, .high=true}},
    .audio={
        .codec=AudioCodec::I2sSimplex,
        .bclk=15, .ws=16, .dout=7, .din=6, .mic_bclk=5, .mic_ws=4,
    },
    .modem={.tx=12, .rx=11, .dtr=-1},
    .open_audio=openRawAudio,
    .open_cellular=openCellular,
};
}
const Hardware& hardware() { return config; }
}
