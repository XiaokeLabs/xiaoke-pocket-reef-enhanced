#include "environment.hpp"
#include "rhythm.hpp"
#include "driver/i2s_std.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <atomic>

namespace band {
namespace {
std::atomic<int> pose{-1};
std::atomic<bool> available{false},knock{false};
std::atomic<Sound> action{Sound::Silent};
std::atomic<int> settings{0};

void runDuplex(i2s_chan_handle_t rx,i2s_chan_handle_t tx) {
    Rhythm rhythm;
    TankSpeaker speaker;
    constexpr int n=Rhythm::blockSize;
    int32_t input[n*2],output[n*2]{};
    int16_t pcm[n],sound[n];
    for(;;) {
        size_t got=0;
        if(i2s_channel_read(rx,input,sizeof(input),&got,150)!=ESP_OK || got!=sizeof(input)) return;
        for(int i=0;i<n;++i) pcm[i]=int16_t(input[2*i]>>16);
        if(rhythm.listen(pcm,speaker.maskingEcho())) knock=true;
        const int dance=rhythm.pose();
        available=true;pose=dance;
        const int config=settings.load();
        const auto cue=action.exchange(Sound::Silent);
        const float wind=(config&127)/100.f;
        speaker.render(sound,n,config>>12,wind,Sky((config>>8)&15),cue,dance>=0);
        for(int i=0;i<n;++i) output[2*i]=output[2*i+1]=int32_t(sound[i])*65536;
        size_t sent=0;
        if(i2s_channel_write(tx,output,sizeof(output),&sent,150)!=ESP_OK || sent!=sizeof(output)) return;
    }
}
void audioTask(void*) {
    i2s_chan_config_t channel=I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO,I2S_ROLE_MASTER);
    channel.dma_desc_num=4;channel.dma_frame_num=Rhythm::blockSize;channel.auto_clear=true;
    i2s_std_config_t format{};
    format.clk_cfg=I2S_STD_CLK_DEFAULT_CONFIG(16000);
    format.slot_cfg=I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT,I2S_SLOT_MODE_STEREO);
    format.gpio_cfg.mclk=I2S_GPIO_UNUSED;format.gpio_cfg.bclk=GPIO_NUM_2;format.gpio_cfg.ws=GPIO_NUM_1;
    format.gpio_cfg.din=GPIO_NUM_42;format.gpio_cfg.dout=GPIO_NUM_41;
    for(;;) {
        i2s_chan_handle_t rx=nullptr,tx=nullptr;
        if(i2s_new_channel(&channel,&tx,&rx)==ESP_OK &&
           i2s_channel_init_std_mode(tx,&format)==ESP_OK && i2s_channel_init_std_mode(rx,&format)==ESP_OK &&
           i2s_channel_enable(tx)==ESP_OK) {
            if(i2s_channel_enable(rx)==ESP_OK) {runDuplex(rx,tx);i2s_channel_disable(rx);}
            i2s_channel_disable(tx);
        }
        available=false;pose=-1;knock=false;
        if(rx) i2s_del_channel(rx);
        if(tx) i2s_del_channel(tx);
        vTaskDelay(pdMS_TO_TICKS(1500));
    }
}
}
void startAudio() { xTaskCreate(audioTask,"reef-audio",8192,nullptr,5,nullptr); }
void setWaterSound(int volume,float strength,Sky sky) {
    settings=(volume<<12)|(int(sky)<<8)|int(strength*100);
}
void playTankSound(Sound sound) {action=sound;}
bool takeKnock() {return knock.exchange(false);}
bool microphoneReady() {return available.load();}
int dancePose() {return pose.load();}
}
