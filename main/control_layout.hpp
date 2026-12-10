// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>

namespace band {
struct ControlMode {
    bool up=false,down=false,back=false,touch=false,round=false;
    bool chord() const {return up&&down;}
    bool single() const {return !up&&!down&&!back;}
};

enum LayoutFlag : uint8_t {
    UpKey=1, DownKey=2, BackKey=4, TouchPanel=8, RoundPanel=16, OptionalTouch=32
};
constexpr ControlMode controlMode(uint8_t flags,bool touchReady=true) {
    return {bool(flags&UpKey),bool(flags&DownKey),bool(flags&BackKey),
            touchReady&&bool(flags&TouchPanel),bool(flags&RoundPanel)};
}
}
