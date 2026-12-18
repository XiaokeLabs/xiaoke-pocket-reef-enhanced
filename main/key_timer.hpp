// SPDX-License-Identifier: MIT
#pragma once
#include "button_input.hpp"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"

namespace band {
class KeyTimer {
    const GameBoard& board_;
    const ControlMode mode_;
    ButtonInput keys_;
    portMUX_TYPE lock_=portMUX_INITIALIZER_UNLOCKED;
    esp_timer_handle_t timer_=nullptr;

    void sample() {
        const auto k=board_.keys();
        const uint32_t now=uint32_t(esp_timer_get_time()/1000);
        portENTER_CRITICAL(&lock_);
        keys_.sample(k,mode_,now);
        portEXIT_CRITICAL(&lock_);
    }
public:
    explicit KeyTimer(const GameBoard& board):board_(board),mode_(board.controls()) {}
    bool start() {
        esp_timer_create_args_t args{};
        args.callback=[](void* ctx){static_cast<KeyTimer*>(ctx)->sample();};
        args.arg=this;
        args.name="reef_keys";
        args.skip_unhandled_events=true;
        if(esp_timer_create(&args,&timer_)!=ESP_OK) {timer_=nullptr;return false;}
        if(esp_timer_start_periodic(timer_,2000)==ESP_OK) return true;
        esp_timer_delete(timer_);
        timer_=nullptr;
        return false;
    }
    ControlEvent read(int row,PrismView view,bool& active) {
        if(!timer_) sample();
        const auto touch=board_.touch();
        portENTER_CRITICAL(&lock_);
        const auto e=keys_.take(mode_,touch,row,view,active);
        portEXIT_CRITICAL(&lock_);
        return e;
    }
    void focus(Page page,bool moved) {
        portENTER_CRITICAL(&lock_);
        keys_.focus(page,moved);
        portEXIT_CRITICAL(&lock_);
    }
};
}
