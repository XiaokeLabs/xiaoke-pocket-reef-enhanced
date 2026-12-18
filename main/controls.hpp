// SPDX-License-Identifier: MIT
#pragma once
#include <iterator>
#include "keys.hpp"
#include "control_layout.hpp"
#include "prism_view.hpp"

namespace band {
enum class Page { Tank, Menu, Climate, Setup, Prism, Play, Habitat };
enum class Control { None, Primary, Previous, Next, Menu, Back, Louder, Quieter, Restart };

struct HitBox {
    int x,y,w,h;
    bool contains(int px,int py) const {
        return px>=x && px<x+w && py>=y && py<y+h;
    }
};
// Round panels use two short rows within the arc. Square panels have
// room for one strip below the sand, including the narrowest aperture.
struct TankButton { HitBox round; int column; };
inline constexpr TankButton FeedButton{{66,207,50,20},2},ToyButton{{124,207,50,20},3};
inline constexpr TankButton EnvironmentButton{{60,184,56,20},0},CareButton{{124,184,56,20},1};
inline constexpr HitBox ReturnButton{70,193,100,24},SetupButton{56,166,128,23};
inline constexpr HitBox MenuMore{54,184,72,28},MenuBack{130,184,56,28};
inline constexpr HitBox PrismBack{82,157,76,25};
inline constexpr HitBox PrismMinus{38,124,42,29},PrismPlus{160,124,42,29},PrismConfirm{84,124,72,29};
// Keep action IDs independent of display order. Round screens omit calibration.
inline constexpr int toySwitchAction=12;
inline constexpr int autoDanceAction=13,skinAction=14;
inline constexpr int careOrder[]={0,1,2,3,4,5,6,toySwitchAction,7,8,9,11,skinAction,autoDanceAction,10};
inline int menuCount(const ControlMode& mode) {return int(std::size(careOrder))-int(mode.round);}
inline int pageRows(const ControlMode& mode) {return mode.round?4:mode.touch?5:8;}
inline int menuAction(int row,const ControlMode& mode) {
    return careOrder[row+(mode.round && row>=8)];
}
inline constexpr int habitatCount=35,mantaRow=32,jellyRow=33, farewellRow=4, clutchRow=7;
inline HitBox menuItem(int row,const ControlMode& mode,int margin=0) {
    if(mode.round) return {39,62+row*30,162,28};
    if(mode.touch) return {39,62+row*24,162,22};
    if(margin) return {margin+6,43+row*17,228-2*margin,17};
    return {14,58+row*18,211,18};
}
// Keep at least 23 rows for the lower controls as the aperture narrows.
inline int bottomLift(int margin) {return std::max(0,margin-8);}
inline HitBox tankButton(TankButton button,int margin,bool round=false) {
    if(round) return button.round;
    return {24+48*button.column,209-bottomLift(margin),48,22};
}
inline int bedLift(const ControlMode& mode,int margin,bool fullHeight) {
    if(mode.round) return mode.touch?25:7;
    return fullHeight?margin-31:bottomLift(margin);
}

struct ControlEvent { Control action=Control::None; int row=-1; };
class ReefControls {
    static constexpr uint32_t restartMs=3000, shortMs=800, doubleMs=350;
    Key primary_,up_,down_,back_,boot_;
    TankKeys tankKeys_;
    uint32_t bootAt_=0,tappedAt_=0,stepAt_=0,chordAt_=0;
    Page tappedPage_=Page::Tank;
    Control pending_=Control::None;
    uint8_t source_=0,pendingSource_=0,lastPins_=0;
    uint32_t heldSince_[2]{};
    bool restartDue_=false;
    int direction_=0;
    bool touchWasDown_=false,blockTouch_=false,drain_=false;
    bool repeating_=false,chord_=false,chordSent_=false;

    static bool list(Page p) {
        return p==Page::Menu || p==Page::Habitat || p==Page::Prism;
    }
    ControlEvent finish() {
        const auto action=pending_;
        pending_=Control::None;
        return {action};
    }
    ControlEvent click(Page page,const ControlMode& mode,Control action,uint8_t source,uint32_t now) {
        const bool single=mode.oneButton() && list(page);
        const bool open=page==Page::Tank && action==Control::Primary && !mode.menuChord() && !mode.back;
        if(!open && (page==Page::Tank || !source)) return {action};
        if(pending_!=Control::None) {
            if(source!=pendingSource_) {pending_=Control::None;return {};}
            // Like Launcher, a single physical key needs two taps to choose.
            // A third tap backs out without committing the selected action.
            if(single && pending_==Control::Next) {
                pending_=Control::Primary;tappedAt_=now;return {};
            }
            pending_=Control::None;
            return {open?Control::Menu:Control::Back};
        }
        tappedAt_=now;tappedPage_=page;pendingSource_=source;
        pending_=single?Control::Next:action;
        return {};
    }
    ControlEvent navigate(bool up,bool down,uint32_t now) {
        if(up && down && !chord_) {
            chord_=true;chordSent_=false;chordAt_=now;
        }
        if(chord_) {
            direction_=0;
            if(!up && !down) chord_=false;
            if(!up || !down) chordAt_=now;
            if(up && down && !chordSent_ && now-chordAt_>=800) {
                chordSent_=true;return {Control::Back};
            }
            return {};
        }
        const int direction=up?-1:down?1:0;
        if(direction!=direction_) {
            direction_=direction;repeating_=false;
        } else if(!direction || now-stepAt_<(repeating_?110u:420u)) return {};
        else repeating_=true;
        if(!direction) return {};
        stepAt_=now;
        return {direction<0?Control::Previous:Control::Next};
    }
public:
    bool active() const {return boot_.stable || primary_.stable || pending_!=Control::None;}
    void cancelClick() {pending_=Control::None;}
    void cancelTarget() {
        cancelClick();
        if(boot_.raw || boot_.stable) drain_=true;
        if(primary_.raw || primary_.stable) primary_.held=true;
    }
    void discard() {
        const bool touch=touchWasDown_;
        *this={};
        touchWasDown_=touch;
    }
    ControlEvent buttons(Page page,const ControlMode& mode,bool primary,bool up,bool down,bool back,
                         bool boot,uint32_t now,uint8_t source=1) {
        if(page!=tappedPage_) cancelClick();
        const bool any=primary || up || down || back;
        const uint8_t pins=boot?(source?source:1):0;
        // Do not add two overlapping short holds into one three-second hold.
        if(pins || lastPins_) {
            for(int i=0;i<2;++i) {
                const int bit=1<<i;
                if(lastPins_&bit) restartDue_|=now-heldSince_[i]>=restartMs;
                else if(pins&bit) heldSince_[i]=now;
            }
            lastPins_=pins;
        }
        // A second press inside the window owns the gesture until release.
        // Never run the first click while the second key is being held.
        ControlEvent elapsed{};
        if(pending_!=Control::None && !boot_.raw && !boot_.stable && !primary_.raw && !primary_.stable &&
           now-tappedAt_>=doubleMs) {
            if(!any && !boot) return finish();
            // The timer can miss a deadline during flash writes. Capture a
            // new leading edge even when delivering an expired single click.
            if((boot || primary) && now-tappedAt_>doubleMs) elapsed=finish();
        }

        blockTouch_=boot || boot_.raw || boot_.stable;
        if(blockTouch_) {
            primary_=up_=down_=back_={};
            tankKeys_={};direction_=0;chord_=false;
            if(boot && !boot_.raw && !boot_.stable) {
                bootAt_=now;source_=pins;restartDue_=false;
            }
            const bool wasDown=boot_.stable;
            boot_.sample(boot,now,restartMs);
            if(boot) {
                drain_|=pins!=source_ || pins==3 || (primary && mode.boot!=BootRole::Primary) ||
                        (back && mode.boot!=BootRole::Back) || (up && mode.boot!=BootRole::Up) ||
                        (down && mode.boot!=BootRole::Down);
            }
            if(!wasDown || boot_.stable) return elapsed;
            const uint32_t duration=boot_.changed-bootAt_;
            if(restartDue_ || duration>=shortMs || drain_ || any) {
                cancelClick();drain_=any;
                return {restartDue_?Control::Restart:Control::None};
            }
            switch(mode.boot) {
            case BootRole::Primary:return click(page,mode,Control::Primary,source_,now);
            case BootRole::Back:return click(page,mode,page==Page::Tank?Control::Menu:Control::Back,source_,now);
            case BootRole::Down:return click(page,mode,Control::Next,source_,now);
            case BootRole::Up:return click(page,mode,Control::Previous,source_,now);
            case BootRole::Separate:return page==Page::Tank?ControlEvent{}:click(page,mode,Control::Back,source_,now);
            }
        }
        if(drain_) {drain_=any;return {};}
        const auto press=primary_.sample(primary,now,shortMs);
        const auto higher=up_.sample(up,now,shortMs),lower=down_.sample(down,now,shortMs);
        const auto backPress=back_.sample(back,now,shortMs);
        if(elapsed.action!=Control::None) return elapsed;
        if(press==Press::Long || (primary && pendingSource_) || up || down || back) cancelClick();
        if(backPress==Press::Short) return {page==Page::Tank?Control::Menu:Control::Back};
        if(press==Press::Short) return click(page,mode,Control::Primary,0,now);
        if(list(page)) return navigate(up_.stable,down_.stable,now);
        if(page==Page::Tank) {
            switch(tankKeys_.sample(up_.stable,down_.stable,higher,lower,now)) {
            case TankKey::Environment:return {Control::Previous};
            case TankKey::Toy:return {Control::Next};
            case TankKey::Louder:return {Control::Louder};
            case TankKey::Quieter:return {Control::Quieter};
            case TankKey::Menu:return {Control::Menu};
            case TankKey::None:break;
            }
        } else {
            if(higher==Press::Short) return {Control::Previous};
            if(lower==Press::Short) return {Control::Next};
        }
        return {};
    }
    ControlEvent pointer(Page page,const ControlMode& mode,bool down,int x,int y,int selected,bool valid=true,PrismView view={}) {
        if(!valid || !mode.touch) return {};
        const bool tap=down&&!touchWasDown_;
        touchWasDown_=down;
        if(blockTouch_ || !tap || !view.touch(x,y)) return {};
        cancelClick();
        if(page==Page::Tank) {
            if(tankButton(EnvironmentButton,view.margin(),mode.round).contains(x,y)) return {Control::Previous};
            if(tankButton(CareButton,view.margin(),mode.round).contains(x,y)) return {Control::Menu};
            if(tankButton(ToyButton,view.margin(),mode.round).contains(x,y)) return {Control::Next};
            if(tankButton(FeedButton,view.margin(),mode.round).contains(x,y)) return {Control::Primary};
        } else if(page==Page::Menu || page==Page::Habitat) {
            const int items=page==Page::Habitat?habitatCount:menuCount(mode);
            const int count=pageRows(mode),first=selected/count*count;
            for(int row=first;row<items && row<first+count;++row)
                if(menuItem(row-first,mode).contains(x,y)) return {Control::Primary,row};
            if(MenuBack.contains(x,y)) return {Control::Back};
            if(MenuMore.contains(x,y)) return {Control::None,first+count<items?first+count:0};
        } else if(page==Page::Prism) {
            if(PrismBack.contains(x,y)) return {Control::Back};
            if(PrismMinus.contains(x,y)) return {Control::Next};
            if(PrismPlus.contains(x,y)) return {Control::Previous};
            if(PrismConfirm.contains(x,y)) return {Control::Primary};
        } else {
            if(ReturnButton.contains(x,y)) return {Control::Back};
            if(page==Page::Setup && SetupButton.contains(x,y)) return {Control::Primary};
        }
        return {};
    }
};
}
