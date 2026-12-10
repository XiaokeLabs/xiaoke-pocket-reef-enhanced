// SPDX-License-Identifier: MIT
#include "audio_stream.hpp"
#include "driver/i2s_std.h"
#include "driver/i2s_pdm.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "soc/soc_caps.h"
#include <algorithm>

namespace reef_board {
namespace {
constexpr int block=160;
class RawAudio final : public AudioStream {
    Audio config_;
    i2s_chan_handle_t rx_=nullptr,tx_=nullptr;
    bool rxEnabled_=false,txEnabled_=false;
    int inputSlots_=1,outputSlots_=1;

    i2s_std_config_t standard(bool capture,bool shared) const {
        const auto& c=config_;
        const int mask=capture?c.microphone_slot_mask:c.speaker_slot_mask;
        const bool stereo=shared || (capture?c.raw_input_slots==2:mask==3);
        const auto mode=stereo?I2S_SLOT_MODE_STEREO:I2S_SLOT_MODE_MONO;
        const auto bits=static_cast<i2s_data_bit_width_t>(c.raw_bits);
        i2s_std_config_t result{};
        result.clk_cfg=I2S_STD_CLK_DEFAULT_CONFIG(16000);
        result.slot_cfg=I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(bits,mode);
        result.slot_cfg.slot_mask=static_cast<i2s_std_slot_mask_t>(shared?3:mask);
        result.gpio_cfg.mclk=I2S_GPIO_UNUSED;
        result.gpio_cfg.bclk=static_cast<gpio_num_t>(capture&&!shared?c.mic_bclk:c.bclk);
        result.gpio_cfg.ws=static_cast<gpio_num_t>(capture&&!shared?c.mic_ws:c.ws);
        result.gpio_cfg.din=static_cast<gpio_num_t>(capture||shared?c.din:-1);
        result.gpio_cfg.dout=static_cast<gpio_num_t>(!capture||shared?c.dout:-1);
        return result;
    }
    bool startRx(bool shared) {
        if(config_.codec==AudioCodec::Pdm) {
#if SOC_I2S_SUPPORTS_PDM_RX
            i2s_pdm_rx_config_t cfg{};
            cfg.clk_cfg=I2S_PDM_RX_CLK_DEFAULT_CONFIG(static_cast<uint32_t>(config_.input_rate));
            cfg.slot_cfg=I2S_PDM_RX_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,I2S_SLOT_MODE_MONO);
            cfg.gpio_cfg.clk=static_cast<gpio_num_t>(config_.mic_ws);
            cfg.gpio_cfg.din=static_cast<gpio_num_t>(config_.din);
            return i2s_channel_init_pdm_rx_mode(rx_,&cfg)==ESP_OK;
#else
            return false;
#endif
        }
        const auto cfg=standard(true,shared);
        return i2s_channel_init_std_mode(rx_,&cfg)==ESP_OK;
    }
public:
    explicit RawAudio(const Audio& config):config_(config) {}
    ~RawAudio() override {
        if(rxEnabled_) i2s_channel_disable(rx_);
        if(txEnabled_) i2s_channel_disable(tx_);
        if(rx_) i2s_del_channel(rx_);
        if(tx_) i2s_del_channel(tx_);
        if(!config_.keep_pa) setOutput(config_.pa,config_.pa_inverted);
        setOutput(config_.rail_pin,!config_.rail_active_high);
    }
    bool open() {
        const auto& c=config_;
        if(c.codec==AudioCodec::None) return false;
        if(!setOutput(c.rail_pin,c.rail_active_high)) return false;
        if(c.rail_pin>=0) vTaskDelay(pdMS_TO_TICKS(10));
        const bool shared=c.codec==AudioCodec::I2sDuplex;
        inputSlots_=shared?2:c.raw_input_slots;
        outputSlots_=shared||c.speaker_slot_mask==3?2:1;
        i2s_chan_config_t ch=I2S_CHANNEL_DEFAULT_CONFIG(c.tx_port,I2S_ROLE_MASTER);
        ch.dma_desc_num=4;ch.dma_frame_num=block;ch.auto_clear=true;
        if(i2s_new_channel(&ch,&tx_,shared?&rx_:nullptr)!=ESP_OK) return false;
        if(!shared) {
            ch.id=c.rx_port;
            if(i2s_new_channel(&ch,nullptr,&rx_)!=ESP_OK) return false;
        }
        const auto cfg=standard(false,shared);
        if(i2s_channel_init_std_mode(tx_,&cfg)!=ESP_OK || !startRx(shared)) return false;
        txEnabled_=i2s_channel_enable(tx_)==ESP_OK;
        rxEnabled_=i2s_channel_enable(rx_)==ESP_OK;
        return txEnabled_ && rxEnabled_ && (c.keep_pa || setOutput(c.pa,!c.pa_inverted));
    }
    bool read(int16_t* pcm,size_t count) override {
        if(count>block) return false;
        const bool doubleRate=config_.input_rate==32000;
        const size_t bytesPerSample=config_.raw_bits/8;
        const size_t requested=count*inputSlots_*bytesPerSample*(doubleRate?2:1);
        uint32_t words[block*2];
        size_t got=0;
        if(requested>sizeof(words) || i2s_channel_read(rx_,words,requested,&got,150)!=ESP_OK || got!=requested)
            return false;
        if(bytesPerSample==4) {
            auto* samples=reinterpret_cast<const int32_t*>(words);
            for(size_t i=0;i<count;++i) pcm[i]=samples[i*inputSlots_]>>16;
        } else {
            auto* samples=reinterpret_cast<const int16_t*>(words);
            for(size_t i=0;i<count;++i) {
                const size_t offset=i*inputSlots_*(doubleRate?2:1);
                pcm[i]=doubleRate?int16_t((int(samples[offset])+samples[offset+inputSlots_])/2):samples[offset];
            }
        }
        return true;
    }
    bool write(const int16_t* pcm,size_t count) override {
        if(count>block) return false;
        uint32_t words[block*2];
        const size_t samples=count*outputSlots_;
        const size_t bytes=samples*config_.raw_bits/8;
        if(config_.raw_bits==32) {
            for(size_t i=0;i<samples;++i) words[i]=uint32_t(int32_t(pcm[i/outputSlots_])*65536);
        } else {
            auto* output=reinterpret_cast<int16_t*>(words);
            for(size_t i=0;i<samples;++i) output[i]=pcm[i/outputSlots_];
        }
        size_t sent=0;
        return i2s_channel_write(tx_,words,bytes,&sent,150)==ESP_OK && sent==bytes;
    }
};
}
std::unique_ptr<AudioStream> openRawAudio(const Audio& config) {
    auto stream=std::make_unique<RawAudio>(config);
    if(!stream->open()) return {};
    return stream;
}
}
