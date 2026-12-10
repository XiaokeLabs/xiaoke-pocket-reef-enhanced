// SPDX-License-Identifier: MIT
#include "audio_stream.hpp"
#include "camera_meter.hpp"
#include "i2c_registry.hpp"
#include "i2c_registers.hpp"

namespace reef_board {
namespace {
void initPower(i2c_master_bus_handle_t bus) {
    I2cRegisters power(bus,0x6a);
    power.Write(0x00,0x08);
    power.Write(0x02,0xdd);
    power.Write(0x07,0x8d);
}
const Hardware config{
    .display={
        .host=SPI3_HOST, .create=esp_lcd_new_panel_st7789,
        .sclk=35, .mosi=34, .cs=36, .dc=45, .reset=-1, .backlight=46,
        .mode=0, .hz=60000000, .x_gap=0, .y_gap=0,
        .mirror_x=false, .mirror_y=false, .swap_xy=false, .invert=true, .bgr=false, .backlight_active_low=false, .round=false
    },
    .keys={.primary=0, .up=-1, .down=17, .back=-1, .exit=0, .primary_alias=-1},
    .touch={.sda=33, .scl=37, .reset=-1, .interrupt=47, .address=21, .clock_hz=100000, .swap_xy=false, .mirror_x=false, .mirror_y=false},
    .power={{.pin=21, .high=true}},
    .audio={
        .codec=AudioCodec::Pdm,
        .bclk=41, .ws=42, .dout=39, .din=38, .mic_bclk=-1, .mic_ws=40,
        .tx_port=1, .rx_port=0, .raw_bits=16, .raw_input_slots=1, .microphone_slot_mask=1, .speaker_slot_mask=3,
        .input_rate=32000, .rail_pin=18, .rail_active_high=false,
    },
    .camera={
        .bus={.sda=1, .scl=2, .port=1},
        .pwdn=4, .reset=-1, .xclk=7, .pclk=10, .vsync=3, .href=5,
        .data={12,14,15,13,11,9,8,6}, .clock_hz=20000000,
        .mirror=true, .flip=true,
        .start=camera_meter::start, .sample=camera_meter::sample, .stop=camera_meter::stop
    },
    .prepare_bus=initPower,
    .open_audio=openRawAudio,
};
}
const Hardware& hardware() { return config; }
}
