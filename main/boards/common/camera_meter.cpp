// SPDX-License-Identifier: MIT
#include "camera_meter.hpp"
#include "camera_light.hpp"
#include "hardware.hpp"
#include "i2c_registry.hpp"
#include "esp_camera.h"

namespace camera_meter {
namespace {
i2c_master_bus_handle_t bus=nullptr;

void releaseBus() {
    base_i2c::Release(bus);
    bus=nullptr;
}
}

bool start() {
    const auto& camera=reef_board::hardware().camera;
    int port=camera.bus.port;
    if(!base_i2c::Acquire(camera.bus.sda,camera.bus.scl,port,bus,port)) return false;
    camera_config_t cfg{};
    cfg.pin_pwdn=camera.pwdn;cfg.pin_reset=camera.reset;cfg.pin_xclk=camera.xclk;
    cfg.pin_sccb_sda=-1;cfg.pin_sccb_scl=-1;cfg.sccb_i2c_port=port;
    cfg.pin_d0=camera.data[0];cfg.pin_d1=camera.data[1];cfg.pin_d2=camera.data[2];cfg.pin_d3=camera.data[3];
    cfg.pin_d4=camera.data[4];cfg.pin_d5=camera.data[5];cfg.pin_d6=camera.data[6];cfg.pin_d7=camera.data[7];
    cfg.pin_vsync=camera.vsync;cfg.pin_href=camera.href;cfg.pin_pclk=camera.pclk;
    cfg.xclk_freq_hz=camera.clock_hz;cfg.ledc_timer=LEDC_TIMER_0;cfg.ledc_channel=LEDC_CHANNEL_0;
    cfg.pixel_format=PIXFORMAT_GRAYSCALE;cfg.frame_size=FRAMESIZE_96X96;
    cfg.fb_count=1;cfg.fb_location=CAMERA_FB_IN_PSRAM;cfg.grab_mode=CAMERA_GRAB_WHEN_EMPTY;
    if(esp_camera_init(&cfg)!=ESP_OK) {releaseBus();return false;}
    auto* s=esp_camera_sensor_get();
    if(s && s->set_hmirror(s,camera.mirror)==0 && s->set_vflip(s,camera.flip)==0 &&
       s->set_aec2(s,0)==0 && s->set_exposure_ctrl(s,0)==0 && s->set_gain_ctrl(s,0)==0 &&
       s->set_aec_value(s,240)==0 && s->set_agc_gain(s,4)==0) return true;
    stop();return false;
}
int sample(int& bias) {
    // With one DMA buffer the queued frame may predate the last reading.
    auto* queued=esp_camera_fb_get();
    if(!queued) return -1;
    esp_camera_fb_return(queued);
    auto* frame=esp_camera_fb_get();
    if(!frame) return -1;
    const int light=frame->format==PIXFORMAT_GRAYSCALE?band::relativeLight(frame->buf,frame->len,&bias):-1;
    esp_camera_fb_return(frame);
    return light;
}
void stop() {
    esp_camera_deinit();
    releaseBus();
}
}
