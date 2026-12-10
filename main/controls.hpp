// SPDX-License-Identifier: MIT
#pragma once
#include "keys.hpp"

namespace band {
enum class Page { Tank, Menu, Climate, Setup };
enum class Control { None, Primary, Previous, Next, Menu, Back, Louder, Quieter, Exit };

struct ControlMode {
    bool up=false,down=false,back=false,touch=false,round=false;
    bool chord() const {return up&&down;}
    bool single() const {return !up&&!down&&!back;}
};

struct HitBox {
    int x,y,w,h;
    bool contains(int px,int py) const {
        return px>=x && px<x+w && py>=y && py<y+h;
    }
};
inline constexpr HitBox FeedButton{66,207,50,20},ToyButton{124,207,50,20};
inline constexpr HitBox EnvironmentButton{60,184,56,20},CareButton{124,184,56,20};
inline constexpr HitBox ReturnButton{70,193,100,24},SetupButton{56,166,128,23};
inline constexpr HitBox MenuMore{70,184,100,28};
inline constexpr int MenuItems=8;
inline HitBox menuItem(int row,bool compact) {
    return compact?HitBox{39,62+row*30,162,28}:HitBox{14,65+row*19,211,19};
}

struct ControlEvent { Control action=Control::None; int row=-1; };
class ReefControls {
    Key primary_,up_,down_,back_,exit_;
    TankKeys tankKeys_;
    uint32_t primaryAt_=0;
    bool primaryWasDown_=false,touchWasDown_=false;
public:
    ControlEvent buttons(Page page,const ControlMode& mode,bool primary,bool up,bool down,bool back,bool exit,uint32_t now) {
        const auto exitPress=exit_.sample(exit,now,3000);
        auto confirm=primary_.sample(primary,now,3000);
        const auto higher=up_.sample(up,now,800),lower=down_.sample(down,now,800);
        const auto backPress=back_.sample(back,now,3000);
        const auto tank=tankKeys_.sample(up_.stable,down_.stable,higher,lower,now);
        if(primary_.stable && !primaryWasDown_) primaryAt_=now;
        primaryWasDown_=primary_.stable;
        if(exitPress==Press::Long) return {Control::Exit};
        if(backPress==Press::Short) return {page==Page::Tank?Control::Menu:Control::Back};
        if(confirm==Press::Short) {
            const bool hold=now-primaryAt_>=800;
            if(!mode.chord() && !mode.back && hold) {
                if(page==Page::Tank) return {Control::Menu};
                return {page==Page::Menu?Control::Primary:Control::Back};
            }
            if(page==Page::Menu && mode.single() && !mode.touch) return {Control::Next};
            return {Control::Primary};
        }
        switch(tank) {
        case TankKey::Environment:return {Control::Previous};
        case TankKey::Toy:return {Control::Next};
        case TankKey::Louder:return {Control::Louder};
        case TankKey::Quieter:return {Control::Quieter};
        case TankKey::Menu:return {Control::Menu};
        case TankKey::None:return {};
        }
        return {};
    }
    ControlEvent pointer(Page page,const ControlMode& mode,bool down,int x,int y,int selected) {
        if(!mode.touch) return {};
        const bool tap=down&&!touchWasDown_;
        touchWasDown_=down;
        if(!tap) return {};
        if(page==Page::Tank) {
            if(EnvironmentButton.contains(x,y)) return {Control::Previous};
            if(CareButton.contains(x,y)) return {Control::Menu};
            if(ToyButton.contains(x,y)) return {Control::Next};
            if(FeedButton.contains(x,y)) return {Control::Primary};
        } else if(page==Page::Menu) {
            const int first=selected/4*4;
            for(int row=first;row<MenuItems && row<first+4;++row)
                if(menuItem(row-first,true).contains(x,y)) return {Control::Primary,row};
            if(MenuMore.contains(x,y)) return {Control::None,first?0:4};
        } else {
            if(ReturnButton.contains(x,y)) return {Control::Back};
            if(page==Page::Setup && SetupButton.contains(x,y)) return {Control::Primary};
        }
        return {};
    }
};
}
