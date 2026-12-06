// SPDX-License-Identifier: MIT
#pragma once
#include <cstddef>
#include <cstdint>
struct GameTouch { int x = 0, y = 0; bool down = false; };
class GameBoard final {
public:
    static constexpr int width = REEF_PANEL_WIDTH, height = REEF_PANEL_HEIGHT;
    bool initialize();
    void present(const uint16_t *, int x = 0, int y = 0, int w = width,
                 int h = height, int stride = width);
    bool touches(GameTouch *, size_t capacity, size_t &count);
    bool boot_down() const;
#if REEF_BUTTON_PANEL
    bool action_key_down(int action) const;
#endif
};
