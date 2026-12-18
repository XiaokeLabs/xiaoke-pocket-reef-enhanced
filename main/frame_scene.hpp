// SPDX-License-Identifier: MIT
#pragma once
#include "screen.hpp"

namespace band {
// The simulation and input thread cannot advance until both regions finish.
// The seabed is more expensive than open water, so give it fewer rows.
struct FrameScene {
    uint16_t* pixels;
    const Tank& tank;
    const Climate& climate;
    const NetworkView& network;
    const UI& ui;
    int pose;
    FrameCache* cache=nullptr;
    void prepare() {
        if(!cache || !cache->bed) {cache=nullptr;return;}
        if(ui.coversTank()) {cache->invalidate();cache=nullptr;return;}
        cache->prepare(pixels,tank,ui);
    }
    int split() const {
        constexpr int horizon=152;
        static_assert(horizon%reef::Coverage::height==0);
        return ui.view().reflected()?reef::H-horizon:horizon;
    }
    void draw(int first,int count) const {
        frame(pixels+first*reef::W,tank,climate,network,ui,pose,first,count,cache);
    }
};
}
