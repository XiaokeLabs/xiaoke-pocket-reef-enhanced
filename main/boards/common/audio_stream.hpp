// SPDX-License-Identifier: MIT
#pragma once
#include "hardware.hpp"
#include "esp_heap_caps.h"
#include <cstddef>
#include <memory>

namespace reef_board {
class AudioStream {
public:
    virtual ~AudioStream()=default;
    virtual bool read(int16_t*,size_t)=0;
    virtual bool write(const int16_t*,size_t)=0;
};

// Each I2S descriptor holds 10 ms at 16 kHz. Two more absorb short
// scheduling stalls and cost at most 5 KiB of extra duplex sample memory.
// Keep the original depth on constrained boards or after a failed setup.
template<class Stream>
std::unique_ptr<AudioStream> openBufferedAudio(const Audio& config) {
    if(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA)>=64*1024) {
        auto stream=std::make_unique<Stream>(config);
        if(stream->open(6)) return stream;
    }
    auto stream=std::make_unique<Stream>(config);
    if(!stream->open(4)) return {};
    return stream;
}
std::unique_ptr<AudioStream> openRawAudio(const Audio&);
std::unique_ptr<AudioStream> openCodecAudio(const Audio&);
}
