// SPDX-License-Identifier: MIT
#pragma once
#include "control_layout.hpp"

struct GameTouch { int x=0,y=0; bool down=false,valid=false; };
struct GameKeys { bool primary,up,down,back,exit; uint8_t source=0; };

class GameBoard final {
public:
    static constexpr int width=REEF_PANEL_WIDTH,height=REEF_PANEL_HEIGHT;
    ~GameBoard();
    bool initialize();
    bool presentRows(const uint16_t* pixels,int top,int rows);
    // Source starts on the first requested row and retains the panel stride.
    bool presentWindow(const uint16_t* pixels,int x,int top,int columns,int rows);
    GameKeys keys() const;
    GameTouch touch() const;
    band::ControlMode controls() const;
};
