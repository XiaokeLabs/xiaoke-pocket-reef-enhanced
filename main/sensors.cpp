#include "environment.hpp"
#include "camera_light.hpp"
#include "esp_camera.h"
#include "esp_timer.h"
#include "driver/i2c_master.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <mutex>
namespace band {
namespace {
Sensors last;
std::mutex guard;
bool add(i2c_master_bus_handle_t bus, uint8_t address, i2c_master_dev_handle_t* device) {
    i2c_device_config_t cfg{};
    cfg.dev_addr_length=I2C_ADDR_BIT_LEN_7; cfg.device_address=address; cfg.scl_speed_hz=100000;
    return i2c_master_bus_add_device(bus,&cfg,device)==ESP_OK;
}
bool startMeter() {
    camera_config_t cfg{};
    cfg.pin_pwdn=-1;cfg.pin_reset=-1;cfg.pin_xclk=15;
    cfg.pin_sccb_sda=-1;cfg.pin_sccb_scl=-1;cfg.sccb_i2c_port=I2C_NUM_0;
    cfg.pin_d0=11;cfg.pin_d1=9;cfg.pin_d2=8;cfg.pin_d3=10;
    cfg.pin_d4=12;cfg.pin_d5=18;cfg.pin_d6=17;cfg.pin_d7=16;
    cfg.pin_vsync=6;cfg.pin_href=7;cfg.pin_pclk=13;
    cfg.xclk_freq_hz=10000000;cfg.ledc_timer=LEDC_TIMER_0;cfg.ledc_channel=LEDC_CHANNEL_0;
    cfg.pixel_format=PIXFORMAT_GRAYSCALE;cfg.frame_size=FRAMESIZE_96X96;
    cfg.fb_count=1;cfg.fb_location=CAMERA_FB_IN_PSRAM;cfg.grab_mode=CAMERA_GRAB_WHEN_EMPTY;
    if(esp_camera_init(&cfg)!=ESP_OK) return false;
    auto* s=esp_camera_sensor_get();
    if(s && s->set_aec2(s,0)==0 && s->set_exposure_ctrl(s,0)==0 && s->set_gain_ctrl(s,0)==0 &&
       s->set_aec_value(s,240)==0 && s->set_agc_gain(s,4)==0) return true;
    esp_camera_deinit();return false;
}
int sampleMeter(int& bias) {
    // With one DMA buffer the queued frame may predate the last reading.
    auto* queued=esp_camera_fb_get();
    if(!queued) return -1;
    esp_camera_fb_return(queued);
    auto* frame=esp_camera_fb_get();
    if(!frame) return -1;
    int level=frame->format==PIXFORMAT_GRAYSCALE ? relativeLight(frame->buf,frame->len,&bias) : -1;
    esp_camera_fb_return(frame);return level;
}
void measure(void*) {
    // SCCB and optional temperature/light probes share the four-key board's bus.
    i2c_master_bus_config_t cfg{};
    cfg.i2c_port=I2C_NUM_0; cfg.sda_io_num=GPIO_NUM_4; cfg.scl_io_num=GPIO_NUM_5;
    cfg.clk_source=I2C_CLK_SRC_DEFAULT; cfg.glitch_ignore_cnt=7; cfg.flags.enable_internal_pullup=true;
    i2c_master_bus_handle_t bus{};
    if (i2c_new_master_bus(&cfg,&bus)!=ESP_OK) {vTaskDelete(nullptr);return;}
    i2c_master_dev_handle_t light{},temp{};
    if (!add(bus,0x23,&light) || !add(bus,0x48,&temp)) {
        if (light) i2c_master_bus_rm_device(light);
        i2c_del_master_bus(bus); vTaskDelete(nullptr); return;
    }
    bool camera=false;
    int64_t retryAt=0;
    for (;;) {
        Sensors next;
        uint8_t raw[2]{};
        const uint8_t singleHigh=0x20, id=0x0f, reading=0;
        bool exposure=i2c_master_probe(bus,0x23,40)==ESP_OK &&
            i2c_master_transmit(light,&singleHigh,1,40)==ESP_OK;
        if (i2c_master_probe(bus,0x48,40)==ESP_OK &&
            i2c_master_transmit_receive(temp,&id,1,raw,2,40)==ESP_OK && ((raw[0]&15)<<8|raw[1])==0x117 &&
            i2c_master_transmit_receive(temp,&reading,1,raw,2,40)==ESP_OK) {
            int16_t sample=static_cast<int16_t>((raw[0]<<8)|raw[1]);
            if (sample >= -55*128 && sample <= 125*128)
                next.temperature10=int(std::lround(sample*(10.f/128)));
        }
        if (exposure) {
            vTaskDelay(pdMS_TO_TICKS(190));
            if (i2c_master_receive(light,raw,2,40)==ESP_OK) next.lux=((raw[0]<<8)|raw[1])*5/6;
        }
        if(next.lux>=0 && camera) {esp_camera_deinit();camera=false;}
        if(next.lux<0) {
            if(!camera && esp_timer_get_time()>=retryAt) {
                camera=startMeter();retryAt=esp_timer_get_time()+60000000;
            }
            if(camera) {
                next.cameraLevel=sampleMeter(next.lightBias);
                if(next.cameraLevel<0) {esp_camera_deinit();camera=false;retryAt=esp_timer_get_time()+60000000;}
            }
        }
        {std::lock_guard<std::mutex> lock(guard); last=next;}
        vTaskDelay(pdMS_TO_TICKS(camera?1000:4000));
    }
}
}
void startSensors() { xTaskCreate(measure,"reef-sensors",6144,nullptr,3,nullptr); }
Sensors sensorView() { std::lock_guard<std::mutex> lock(guard); return last; }
}
