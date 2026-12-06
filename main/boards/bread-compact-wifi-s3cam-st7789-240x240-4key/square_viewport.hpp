// SPDX-License-Identifier: MIT
#pragma once

#include <cstddef>
#include <cstdint>

struct SquareViewport {
  static constexpr int side = 240, source_width = side, source_height = side;

  struct Region {
    int left, top, right, bottom;
  };

  static constexpr Region region(int x, int y, int width, int height) {
    return {x, y, x + width, y + height};
  }

  static constexpr bool valid(int x, int y, int width, int height, int stride) {
    return x >= 0 && x < source_width && y >= 0 && y < source_height
        && width > 0 && width <= source_width - x && height > 0 && height <= source_height - y
        && stride >= width;
  }

  static uint16_t pixel(const uint16_t* source, int stride, int source_x, int source_y, int x, int y) {
    const auto row = static_cast<std::size_t>(y - source_y);
    return source[row * stride + x - source_x];
  }
};
