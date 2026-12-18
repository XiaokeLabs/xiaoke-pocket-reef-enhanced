// SPDX-License-Identifier: MIT
#pragma once
#include "controls.hpp"
#include "boards/game_board.hpp"

namespace band {
// The sampler never touches the tank, LCD, networking or storage. Only
// completed gestures cross from the GPIO clock to the rendering loop.
class ButtonInput {
    static constexpr unsigned capacity=8;
    ReefControls controls_;
    Page page_=Page::Tank;
    Control events_[capacity]{};
    unsigned first_=0,count_=0;
    bool armed_=false,released_=false,down_=false,restart_=false;
    uint32_t releasedAt_=0;
    void discard() {
        count_=first_=0;
        controls_.discard();
        if(down_) armed_=released_=false;
    }
public:
    void sample(const GameKeys& k,const ControlMode& mode,uint32_t now) {
        down_=k.primary || k.up || k.down || k.back || k.exit;
        if(!armed_) {
            // Never interpret a key carried through launch as a new press.
            if(down_) released_=false;
            else if(!released_) {released_=true;releasedAt_=now;}
            else if(now-releasedAt_>=Key::debounceMs) armed_=true;
            return;
        }
        const auto event=controls_.buttons(page_,mode,k.primary,k.up,k.down,k.back,k.exit,now,k.source);
        if(event.action==Control::None) return;
        if(event.action==Control::Restart) {restart_=true;return;}
        // A completed Back also cancels any unpresented steps on this page.
        if(event.action==Control::Back) count_=first_=0;
        if(count_==capacity) {discard();return;}
        events_[(first_+count_)%capacity]=event.action;
        ++count_;
    }
    ControlEvent take(const ControlMode& mode,const GameTouch& touch,int row,PrismView view,bool& active) {
        const auto tap=controls_.pointer(page_,mode,touch.down,touch.x,touch.y,row,touch.valid,view);
        active=controls_.active();
        if(restart_) {restart_=false;return {Control::Restart};}
        if(!count_) return tap;
        const auto action=events_[first_];
        first_=(first_+1)%capacity;
        --count_;
        return {action};
    }
    void focus(Page page,bool moved) {
        if(page!=page_) {
            page_=page;
            discard();
        } else if(moved) {
            controls_.cancelTarget();
            // A delayed confirmation belongs to the row on screen when
            // the finger landed. Keep consecutive navigation events only.
            for(unsigned i=0;i<count_;++i) {
                const auto e=events_[(first_+i)%capacity];
                if(e!=Control::Previous && e!=Control::Next) {count_=i;break;}
            }
        }
    }
};
}
