#pragma once
#include "canvas.hpp"

namespace band::prism {
// RGB565 values are sent directly to the ST7789. The large empty areas stay
// close to black so the reflected water does not veil the lit subjects.
using reef::rgb;
inline constexpr auto waterTop=rgb(2,11,17), waterDeep=rgb(0,1,3);
inline constexpr auto skyTop=rgb(4,22,34), skyNight=rgb(2,9,19), horizon=rgb(9,41,50);
inline constexpr auto panel=rgb(3,13,21), selected=rgb(14,56,62);
inline constexpr auto white=rgb(255,255,255), mint=rgb(211,255,240), ice=rgb(218,255,255);
inline constexpr auto lemon=rgb(255,255,179), peach=rgb(255,250,199), rose=rgb(255,241,248);
inline constexpr auto lilac=rgb(247,247,255), surface=rgb(205,255,248);
// Chroma on fins and outer contours keeps the pale lit faces distinguishable.
inline constexpr auto yellowEdge=rgb(255,234,37), pinkEdge=rgb(255,163,210), aquaEdge=rgb(58,255,216);
}
