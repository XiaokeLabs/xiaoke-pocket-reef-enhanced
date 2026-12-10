// SPDX-License-Identifier: MIT
#pragma once
#include "control_layout.hpp"
#include "driver/i2c_master.h"
#include "driver/spi_master.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_vendor.h"
#include <memory>

namespace reef_board {
struct Display {
    spi_host_device_t host;
    esp_err_t (*create)(esp_lcd_panel_io_handle_t,const esp_lcd_panel_dev_config_t*,esp_lcd_panel_handle_t*);
    int sclk,mosi,cs,dc,reset,backlight,mode,hz,x_gap,y_gap;
    bool mirror_x,mirror_y,swap_xy,invert,bgr,backlight_active_low,round;
    esp_err_t (*after_init)(esp_lcd_panel_io_handle_t)=nullptr;
};

struct Keys {
    int primary=-1,up=-1,down=-1,back=-1,exit=-1,primary_alias=-1;
};

struct Touch {
    int sda=-1,scl=-1,reset=-1,interrupt=-1,address=0x15,clock_hz=100000;
    bool swap_xy=false,mirror_x=false,mirror_y=false;
    int presence=-1;
};

struct Output { int pin=-1; bool high=false; };
struct SensorBus { int sda=-1,scl=-1,port=0; };
struct Modem { int tx=-1,rx=-1,dtr=-1; };

enum class AudioCodec { None, I2sSimplex, I2sDuplex, Es8311, Pdm };
struct Audio {
    AudioCodec codec=AudioCodec::None;
    int sda=-1,scl=-1,i2c_port=0,mclk=-1,bclk=-1,ws=-1,dout=-1,din=-1,pa=-1;
    int mic_bclk=-1,mic_ws=-1,tx_port=0,rx_port=1,raw_bits=32,raw_input_slots=1;
    int microphone_slot_mask=1,speaker_slot_mask=1,input_rate=16000,mclk_multiple=256;
    int address=0x30,input_address=0x80,input_slots=1,input_gain=24;
    int rail_pin=-1;
    bool rail_active_high=true,use_mclk=true,pa_inverted=false,keep_pa=false;
};

struct Camera {
    SensorBus bus{};
    int pwdn=-1,reset=-1,xclk=-1,pclk=-1,vsync=-1,href=-1;
    int data[8]{};
    int clock_hz=0;
    bool mirror=false,flip=false;
    bool (*start)()=nullptr;
    int (*sample)(int&)=nullptr;
    void (*stop)()=nullptr;
};

class AudioStream;
class CellularNetwork;

// The host replay reads this record from the same application image as the device.
struct NativeLayout {
    char signature[15];
    uint8_t flags;
};
static_assert(sizeof(NativeLayout)==16);
struct Hardware {
    Display display;
    Keys keys;
    Touch touch{};
    Output power[2]{};
    Audio audio{};
    SensorBus sensors{};
    Camera camera{};
    Modem modem{};
    void (*prepare_bus)(i2c_master_bus_handle_t)=nullptr;
    std::unique_ptr<AudioStream> (*open_audio)(const Audio&)=nullptr;
    std::unique_ptr<CellularNetwork> (*open_cellular)(const Modem&)=nullptr;
    NativeLayout layout{"REEF_LAYOUT_V1",static_cast<uint8_t>(
        (keys.up>=0?band::UpKey:0) | (keys.down>=0?band::DownKey:0) |
        (keys.back>=0?band::BackKey:0) | (touch.sda>=0?band::TouchPanel:0) |
        (display.round?band::RoundPanel:0) | (touch.presence>=0?band::OptionalTouch:0))};
};
const Hardware& hardware();
bool setOutput(int pin,bool high);
}
