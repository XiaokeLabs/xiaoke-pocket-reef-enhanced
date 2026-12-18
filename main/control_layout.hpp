// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>

namespace band {
enum class BootRole { Primary, Back, Down, Up, Separate };
constexpr BootRole bootRole(int pin,int primary,int up,int down,int back) {
    if(pin<0) return BootRole::Separate;
    return pin==primary?BootRole::Primary:pin==back?BootRole::Back:
           pin==down?BootRole::Down:pin==up?BootRole::Up:BootRole::Separate;
}
struct ControlMode {
    bool up=false,down=false,back=false,touch=false,round=false;
    bool chord() const {return up&&down;}
    BootRole boot=BootRole::Primary;
    bool menuChord() const {return chord() && boot!=BootRole::Down && boot!=BootRole::Up;}
    bool single() const {return !up&&!down&&!back;}
    bool oneButton() const {return single()&&!touch;}
};

enum LayoutFlag : uint8_t {
    UpKey=1, DownKey=2, BackKey=4, TouchPanel=8, RoundPanel=16, OptionalTouch=32
};
constexpr ControlMode controlMode(uint8_t flags,bool touchReady=true) {
    return {bool(flags&UpKey),bool(flags&DownKey),bool(flags&BackKey),
            touchReady&&bool(flags&TouchPanel),bool(flags&RoundPanel)};
}
}
