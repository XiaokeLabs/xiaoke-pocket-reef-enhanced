// SPDX-License-Identifier: MIT
#include "audio_stream.hpp"
#include "i2c_registry.hpp"
#include "driver/i2s_std.h"
#include "driver/i2s_tdm.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"
#include "es8311_codec.h"
#include "es7210_adc.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace reef_board {
namespace {
class CodecAudio final : public AudioStream {
    Audio config_;
    i2c_master_bus_handle_t bus_=nullptr;
    bool rxEnabled_=false,txEnabled_=false;
    i2s_chan_handle_t tx_=nullptr,rx_=nullptr;
    const audio_codec_data_if_t* data_=nullptr;
    const audio_codec_ctrl_if_t* dacControl_=nullptr;
    const audio_codec_ctrl_if_t* adcControl_=nullptr;
    const audio_codec_gpio_if_t* gpio_=nullptr;
    const audio_codec_if_t* dac_=nullptr;
    const audio_codec_if_t* adc_=nullptr;
    esp_codec_dev_handle_t in_=nullptr,out_=nullptr;

    bool channels() {
        const auto& c=config_;
        i2s_chan_config_t ch=I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0,I2S_ROLE_MASTER);
        ch.dma_desc_num=4;ch.dma_frame_num=160;ch.auto_clear=true;
        if(i2s_new_channel(&ch,&tx_,&rx_)!=ESP_OK) return false;
        i2s_std_config_t format{};
        format.clk_cfg=I2S_STD_CLK_DEFAULT_CONFIG(16000);
        format.clk_cfg.mclk_multiple=static_cast<i2s_mclk_multiple_t>(c.mclk_multiple);
        format.slot_cfg=I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,I2S_SLOT_MODE_STEREO);
        format.gpio_cfg.mclk=static_cast<gpio_num_t>(c.mclk);
        format.gpio_cfg.bclk=static_cast<gpio_num_t>(c.bclk);
        format.gpio_cfg.ws=static_cast<gpio_num_t>(c.ws);
        format.gpio_cfg.dout=static_cast<gpio_num_t>(c.dout);
        format.gpio_cfg.din=static_cast<gpio_num_t>(c.din);
        if(i2s_channel_init_std_mode(tx_,&format)!=ESP_OK) return false;
        if(c.input_slots==4) {
#if SOC_I2S_SUPPORTS_TDM
            i2s_tdm_config_t tdm{};
            tdm.clk_cfg=I2S_TDM_CLK_DEFAULT_CONFIG(16000);
            tdm.clk_cfg.mclk_multiple=format.clk_cfg.mclk_multiple;
            tdm.slot_cfg=I2S_TDM_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,I2S_SLOT_MODE_STEREO,
                                                            static_cast<i2s_tdm_slot_mask_t>(15));
            tdm.gpio_cfg.mclk=format.gpio_cfg.mclk;tdm.gpio_cfg.bclk=format.gpio_cfg.bclk;
            tdm.gpio_cfg.ws=format.gpio_cfg.ws;tdm.gpio_cfg.din=format.gpio_cfg.din;
            tdm.gpio_cfg.dout=I2S_GPIO_UNUSED;
            if(i2s_channel_init_tdm_mode(rx_,&tdm)!=ESP_OK) return false;
#else
            return false;
#endif
        } else if(i2s_channel_init_std_mode(rx_,&format)!=ESP_OK) return false;
        txEnabled_=i2s_channel_enable(tx_)==ESP_OK;
        rxEnabled_=i2s_channel_enable(rx_)==ESP_OK;
        return txEnabled_&&rxEnabled_;
    }

public:
    explicit CodecAudio(const Audio& config):config_(config) {}
    ~CodecAudio() override {
        if(in_) esp_codec_dev_delete(in_);
        if(out_) esp_codec_dev_delete(out_);
        if(adc_) audio_codec_delete_codec_if(adc_);
        if(dac_) audio_codec_delete_codec_if(dac_);
        if(adcControl_) audio_codec_delete_ctrl_if(adcControl_);
        if(dacControl_) audio_codec_delete_ctrl_if(dacControl_);
        if(gpio_) audio_codec_delete_gpio_if(gpio_);
        if(data_) audio_codec_delete_data_if(data_);
        if(txEnabled_) i2s_channel_disable(tx_);
        if(rxEnabled_) i2s_channel_disable(rx_);
        if(tx_) i2s_del_channel(tx_);
        if(rx_) i2s_del_channel(rx_);
        base_i2c::Release(bus_);
        if(!config_.keep_pa) setOutput(config_.pa,config_.pa_inverted);
    }

    bool open() {
        const auto& c=config_;
        int port=0;
        if(!base_i2c::Acquire(c.sda,c.scl,c.i2c_port,bus_,port) || !channels()) return false;
        audio_codec_i2s_cfg_t data{};
        data.port=I2S_NUM_0;data.rx_handle=rx_;data.tx_handle=tx_;
        data_=audio_codec_new_i2s_data(&data);
        audio_codec_i2c_cfg_t bus{};
        bus.port=port;bus.addr=c.address;bus.bus_handle=bus_;
        dacControl_=audio_codec_new_i2c_ctrl(&bus);
        gpio_=audio_codec_new_gpio();
        if(!data_ || !dacControl_ || !gpio_) return false;
        uint8_t reset=0x1f;
        if(dacControl_->write_reg(dacControl_,0,1,&reset,1)!=0) return false;
        vTaskDelay(pdMS_TO_TICKS(5));
        es8311_codec_cfg_t dac{};
        dac.ctrl_if=dacControl_;dac.gpio_if=gpio_;
        dac.codec_mode=c.input_slots==4?ESP_CODEC_DEV_WORK_MODE_DAC:ESP_CODEC_DEV_WORK_MODE_BOTH;
        dac.pa_pin=c.keep_pa?-1:c.pa;dac.pa_reverted=c.pa_inverted;
        dac.use_mclk=c.use_mclk;dac.mclk_div=c.mclk_multiple;
        dac.hw_gain.pa_voltage=5;dac.hw_gain.codec_dac_voltage=3.3;
        dac_=es8311_codec_new(&dac);
        if(!dac_) return false;
        if(c.input_slots==4) {
            bus.addr=c.input_address;
            adcControl_=audio_codec_new_i2c_ctrl(&bus);
            if(!adcControl_) return false;
            es7210_codec_cfg_t adc{};
            adc.ctrl_if=adcControl_;adc.mic_selected=15;
            adc_=es7210_codec_new(&adc);
            if(!adc_) return false;
        }
        esp_codec_dev_cfg_t endpoint{};
        endpoint.dev_type=ESP_CODEC_DEV_TYPE_OUT;endpoint.codec_if=dac_;endpoint.data_if=data_;
        out_=esp_codec_dev_new(&endpoint);
        if(!out_) return false;
        esp_codec_set_disable_when_closed(out_,false);
        esp_codec_dev_sample_info_t format{};
        format.bits_per_sample=16;format.channel=1;format.sample_rate=16000;
        format.mclk_multiple=c.mclk_multiple;
        if(esp_codec_dev_open(out_,&format)!=ESP_CODEC_DEV_OK) return false;
        endpoint.dev_type=ESP_CODEC_DEV_TYPE_IN;endpoint.codec_if=adc_?adc_:dac_;
        in_=esp_codec_dev_new(&endpoint);
        if(!in_) return false;
        esp_codec_set_disable_when_closed(in_,false);
        format.channel=c.input_slots;format.channel_mask=ESP_CODEC_DEV_MAKE_CHANNEL_MASK(0);
        return esp_codec_dev_open(in_,&format)==ESP_CODEC_DEV_OK &&
               esp_codec_dev_set_in_gain(in_,c.input_gain)==ESP_CODEC_DEV_OK &&
               esp_codec_dev_set_out_vol(out_,50)==ESP_CODEC_DEV_OK &&
               ((c.keep_pa && c.pa==hardware().display.backlight) || setOutput(c.pa,!c.pa_inverted));
    }

    bool read(int16_t* samples,size_t n) override {
        return esp_codec_dev_read(in_,samples,n*sizeof(int16_t))==ESP_CODEC_DEV_OK;
    }
    bool write(const int16_t* samples,size_t n) override {
        return esp_codec_dev_write(out_,const_cast<int16_t*>(samples),n*sizeof(int16_t))==ESP_CODEC_DEV_OK;
    }
};
}
std::unique_ptr<AudioStream> openCodecAudio(const Audio& config) {
    auto stream=std::make_unique<CodecAudio>(config);
    if(!stream->open()) return {};
    return stream;
}
}
