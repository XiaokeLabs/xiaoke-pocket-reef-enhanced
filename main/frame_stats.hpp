// SPDX-License-Identifier: MIT
#pragma once
#include <algorithm>
#include <atomic>
#include <cstdint>

namespace band {
// app_main runs at priority 1. Let CPU-bound TLS share time with both
// halves of a frame, including on single-core boards.
inline constexpr unsigned framePriority=1;

// Only one transport owns forecasting at a time. Even values denote idle.
// Keep both edges so a whole fetch between two presents is visible too.
class ForecastActivity {
    inline static std::atomic<uint32_t> epoch{0};
public:
    ForecastActivity() {++epoch;}
    ~ForecastActivity() {++epoch;}
    ForecastActivity(const ForecastActivity&)=delete;
    ForecastActivity& operator=(const ForecastActivity&)=delete;
    static uint32_t sample() {return epoch.load(std::memory_order_relaxed);}
    static bool overlaps(uint32_t from,uint32_t to) {return (from&1u) || from!=to;}
};

struct FrameTrace {
    uint32_t weatherStart=0,weatherEnd=0;
    unsigned inputMs=0,webMs=0,simulationMs=0,saveMs=0;
    enum View : uint8_t { Tank, Play, Other };
    View view=Tank;
    bool unchanged=false;
};

// Count completed frames, including those already identical to the LCD.
// Retain the last good timestamp across
// reports so a retry or a stalled task cannot hide at a minute boundary.
struct FrameStats {
    uint64_t start=0,previous=0;
    unsigned frames=0,failed=0,work=0,gap=0;
    unsigned play=0,other=0,unchanged=0;
    bool record(uint64_t begin,uint64_t end,bool complete,const FrameTrace& trace={}) {
        if(!previous && !frames && !failed) start=previous=begin;
        work=std::max(work,unsigned(end-begin));
        gap=std::max(gap,unsigned(end-previous));
        if(complete) {
            ++frames;previous=end;
            play+=trace.view==FrameTrace::Play;
            other+=trace.view==FrameTrace::Other;
            unchanged+=trace.unchanged;
        }
        else ++failed;
        return end-start>=60000;
    }
    void reset(uint64_t now) {start=now;frames=failed=work=gap=play=other=unchanged=0;}
};
}
