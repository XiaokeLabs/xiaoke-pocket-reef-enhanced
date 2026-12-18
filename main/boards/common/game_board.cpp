// SPDX-License-Identifier: MIT
#include "game_board.hpp"
#include "hardware.hpp"
#include "i2c_registry.hpp"
#include "driver/gpio.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_touch_cst816s.h"
#include "freertos/semphr.h"
#include <algorithm>

namespace {
constexpr int stripeRows=8;
esp_lcd_panel_handle_t panel=nullptr;
esp_lcd_panel_io_handle_t io=nullptr,touchIo=nullptr;
esp_lcd_touch_handle_t pointer=nullptr;
i2c_master_bus_handle_t touchBus=nullptr;
bool busStarted=false,frameSent=false,transferPending=false;
StaticSemaphore_t doneStorage;
SemaphoreHandle_t done=nullptr;
uint16_t* stripe=nullptr;

bool transferFinished(esp_lcd_panel_io_handle_t,esp_lcd_panel_io_event_data_t*,void*) {
    BaseType_t wake=pdFALSE;
    xSemaphoreGiveFromISR(done,&wake);
    return wake==pdTRUE;
}

// A timed-out transfer still owns the DMA buffer until its callback runs.
bool awaitTransfer() {
    if(!transferPending) return true;
    if(xSemaphoreTake(done,pdMS_TO_TICKS(1000))!=pdTRUE) return false;
    transferPending=false;
    return true;
}

bool input(int pin,bool pull=true) {
    if(pin<0) return true;
    gpio_config_t config{};
    config.pin_bit_mask=UINT64_C(1)<<pin;
    config.mode=GPIO_MODE_INPUT;
    config.pull_up_en=pull?GPIO_PULLUP_ENABLE:GPIO_PULLUP_DISABLE;
    return gpio_config(&config)==ESP_OK;
}

bool held(int pin) {
    return pin>=0 && gpio_get_level(static_cast<gpio_num_t>(pin))==0;
}

void initTouch(const reef_board::Touch& touch,void (*prepareBus)(i2c_master_bus_handle_t)) {
    if(touch.sda<0 || (touch.presence>=0 && (!input(touch.presence,false) || held(touch.presence)))) return;
    int port=0;
    if(!base_i2c::Acquire(touch.sda,touch.scl,0,touchBus,port)) return;
    if(prepareBus) prepareBus(touchBus);
    esp_lcd_panel_io_i2c_config_t bus{};
    bus.dev_addr=touch.address;
    bus.scl_speed_hz=touch.clock_hz;
    bus.control_phase_bytes=1;
    bus.lcd_cmd_bits=8;
    bus.flags.disable_control_phase=1;
    if(esp_lcd_new_panel_io_i2c(touchBus,&bus,&touchIo)!=ESP_OK) return;
    esp_lcd_touch_config_t config{};
    config.x_max=GameBoard::width-1;
    config.y_max=GameBoard::height-1;
    config.rst_gpio_num=static_cast<gpio_num_t>(touch.reset);
    config.int_gpio_num=static_cast<gpio_num_t>(touch.interrupt);
    config.flags.swap_xy=touch.swap_xy;
    config.flags.mirror_x=touch.mirror_x;
    config.flags.mirror_y=touch.mirror_y;
    if(esp_lcd_touch_new_i2c_cst816s(touchIo,&config,&pointer)!=ESP_OK) {
        pointer=nullptr;
        esp_lcd_panel_io_del(touchIo);touchIo=nullptr;
    }
}
}

bool reef_board::setOutput(int pin,bool high) {
    if(pin<0) return true;
    const auto gpio=static_cast<gpio_num_t>(pin);
    return gpio_set_level(gpio,high)==ESP_OK && gpio_set_direction(gpio,GPIO_MODE_OUTPUT)==ESP_OK;
}

GameBoard::~GameBoard() {
    if(pointer) esp_lcd_touch_del(pointer);
    if(touchIo) esp_lcd_panel_io_del(touchIo);
    base_i2c::Release(touchBus);
    if(panel) esp_lcd_panel_del(panel);
    if(io) esp_lcd_panel_io_del(io);
    if(busStarted) spi_bus_free(reef_board::hardware().display.host);
    if(done) vSemaphoreDelete(done);
    heap_caps_free(stripe);
}

bool GameBoard::initialize() {
    const auto& hw=reef_board::hardware();
    for(const auto& pin:hw.power)
        if(!reef_board::setOutput(pin.pin,pin.high)) return false;
    initTouch(hw.touch,hw.prepare_bus);
    const auto& cfg=hw.display;
    if(!reef_board::setOutput(cfg.backlight,cfg.backlight_active_low)) return false;
    const auto& k=hw.keys;
    for(int pin:{k.primary,k.up,k.down,k.back,k.exit,k.primary_alias})
        if(!input(pin)) return false;
    constexpr size_t stripeBytes=width*stripeRows*sizeof(uint16_t);
    stripe=static_cast<uint16_t*>(heap_caps_aligned_alloc(64,stripeBytes,MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA));
    done=xSemaphoreCreateBinaryStatic(&doneStorage);
    if(!stripe || !done) return false;
    spi_bus_config_t bus{};
    bus.sclk_io_num=cfg.sclk;
    bus.mosi_io_num=cfg.mosi;
    bus.miso_io_num=bus.quadwp_io_num=bus.quadhd_io_num=-1;
    bus.max_transfer_sz=stripeBytes;
    if(spi_bus_initialize(cfg.host,&bus,SPI_DMA_CH_AUTO)!=ESP_OK) return false;
    busStarted=true;
    esp_lcd_panel_io_spi_config_t link{};
    link.cs_gpio_num=static_cast<gpio_num_t>(cfg.cs);
    link.dc_gpio_num=static_cast<gpio_num_t>(cfg.dc);
    link.spi_mode=cfg.mode;
    link.pclk_hz=cfg.hz;
    link.lcd_cmd_bits=link.lcd_param_bits=8;
    link.trans_queue_depth=1;
    link.on_color_trans_done=transferFinished;
    if(esp_lcd_new_panel_io_spi(cfg.host,&link,&io)!=ESP_OK) return false;
    esp_lcd_panel_dev_config_t driver{};
    driver.reset_gpio_num=static_cast<gpio_num_t>(cfg.reset);
    driver.rgb_ele_order=cfg.bgr?LCD_RGB_ELEMENT_ORDER_BGR:LCD_RGB_ELEMENT_ORDER_RGB;
    driver.bits_per_pixel=16;
    if(cfg.create(io,&driver,&panel)!=ESP_OK ||
       esp_lcd_panel_reset(panel)!=ESP_OK || esp_lcd_panel_init(panel)!=ESP_OK ||
       (cfg.after_init && cfg.after_init(io)!=ESP_OK) ||
       esp_lcd_panel_invert_color(panel,cfg.invert)!=ESP_OK ||
       esp_lcd_panel_swap_xy(panel,cfg.swap_xy)!=ESP_OK ||
       esp_lcd_panel_mirror(panel,cfg.mirror_x,cfg.mirror_y)!=ESP_OK ||
       esp_lcd_panel_set_gap(panel,cfg.x_gap,cfg.y_gap)!=ESP_OK) return false;
    return true;
}

bool GameBoard::presentWindow(const uint16_t* pixels,int x,int top,int columns,int rows) {
    if(!pixels || x<0 || x>=width || top<0 || top>=height || columns<=0 || columns>width-x ||
       rows<=0 || rows>height-top || rows>stripeRows || !awaitTransfer()) return false;
    for(int row=0;row<rows;++row) {
        const uint16_t* source=pixels+row*width+x;
        for(int i=0;i<columns;++i) stripe[row*columns+i]=__builtin_bswap16(source[i]);
    }
    if(esp_lcd_panel_draw_bitmap(panel,x,top,x+columns,top+rows,stripe)!=ESP_OK) return false;
    transferPending=true;
    return awaitTransfer();
}

bool GameBoard::presentRows(const uint16_t* pixels,int top,int rows) {
    if(!pixels || top<0 || rows<=0 || rows>height-top) return false;
    for(int first=0;first<rows;first+=stripeRows) {
        const int count=std::min(stripeRows,rows-first);
        if(!presentWindow(pixels+first*width,0,top+first,width,count)) return false;
    }
    if(!frameSent && top+rows==height) {
        const auto& cfg=reef_board::hardware().display;
        frameSent=esp_lcd_panel_disp_on_off(panel,true)==ESP_OK &&
                  reef_board::setOutput(cfg.backlight,!cfg.backlight_active_low);
        return frameSent;
    }
    return true;
}

GameKeys GameBoard::keys() const {
    const auto& k=reef_board::hardware().keys;
    // A shared pin must have the same level in both roles throughout this frame.
    const bool native=held(k.exit),alias=held(k.primary_alias);
    const bool boot=native || (k.exit==k.primary && alias);
    const auto pressed=[&](int pin){return pin==k.exit?boot:held(pin);};
    return {pressed(k.primary) || (k.primary!=k.exit && alias),
            pressed(k.up),pressed(k.down),pressed(k.back),boot,
            uint8_t((native?1:0) | (k.exit==k.primary && alias?2:0))};
}

GameTouch GameBoard::touch() const {
    if(!pointer || esp_lcd_touch_read_data(pointer)!=ESP_OK) return {};
    esp_lcd_touch_point_data_t point{};
    uint8_t count=0;
    if(esp_lcd_touch_get_data(pointer,&point,&count,1)!=ESP_OK) return {};
    if(!count) return {0,0,false,true};
    if(point.x>=width || point.y>=height) return {};
    return {point.x,point.y,true,true};
}

band::ControlMode GameBoard::controls() const {
    const auto& hw=reef_board::hardware();
    auto mode=band::controlMode(hw.layout.flags,pointer!=nullptr);
    const auto& k=hw.keys;
    mode.boot=band::bootRole(k.exit,k.primary,k.up,k.down,k.back);
    return mode;
}
