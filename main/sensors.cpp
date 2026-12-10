#include "environment.hpp"
#include "hardware.hpp"
#include "i2c_registry.hpp"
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
void measure(void*) {
    const auto& hw=reef_board::hardware();
    i2c_master_bus_handle_t bus=nullptr;
    int port=hw.sensors.port;
    i2c_master_dev_handle_t light{},temp{};
    if(hw.sensors.sda>=0 && base_i2c::Acquire(hw.sensors.sda,hw.sensors.scl,port,bus,port)) {
        add(bus,0x23,&light);add(bus,0x48,&temp);
        if(!light && !temp) base_i2c::Release(bus);
    }
    bool camera=false;
    int64_t retryAt=0;
    for (;;) {
        Sensors next;
        uint8_t raw[2]{};
        const uint8_t singleHigh=0x20, id=0x0f, reading=0;
        bool exposure=light && i2c_master_probe(bus,0x23,40)==ESP_OK &&
            i2c_master_transmit(light,&singleHigh,1,40)==ESP_OK;
        if (temp && i2c_master_probe(bus,0x48,40)==ESP_OK &&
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
        if(next.lux>=0 && camera) {hw.camera.stop();camera=false;}
        if(next.lux<0 && hw.camera.start) {
            if(!camera && esp_timer_get_time()>=retryAt) {
                camera=hw.camera.start();retryAt=esp_timer_get_time()+60000000;
            }
            if(camera) {
                next.cameraLevel=hw.camera.sample(next.lightBias);
                if(next.cameraLevel<0) {hw.camera.stop();camera=false;retryAt=esp_timer_get_time()+60000000;}
            }
        }
        {std::lock_guard<std::mutex> lock(guard); last=next;}
        vTaskDelay(pdMS_TO_TICKS(camera?1000:4000));
    }
}
}
void startSensors() {
    const auto& hw=reef_board::hardware();
    if(hw.sensors.sda>=0 || hw.camera.start) xTaskCreate(measure,"reef-sensors",6144,nullptr,3,nullptr);
}
Sensors sensorView() { std::lock_guard<std::mutex> lock(guard); return last; }
}
