// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>

struct GameTouch { int x=0,y=0; bool down=false; };
struct GameKeys { bool primary,up,down,back,exit; };
struct GameControls { bool up,down,back,touch,round; };

class GameBoard final {
public:
    static constexpr int width=REEF_PANEL_WIDTH,height=REEF_PANEL_HEIGHT;
    ~GameBoard();
    bool initialize();
    bool presentRows(const uint16_t* pixels,int top,int rows);
    GameKeys keys() const;
    GameTouch touch() const;
    GameControls controls() const;
};
