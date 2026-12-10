// SPDX-License-Identifier: MIT
#pragma once
#include "hardware.hpp"
#include <cstddef>
#include <memory>

namespace reef_board {
class AudioStream {
public:
    virtual ~AudioStream()=default;
    virtual bool read(int16_t*,size_t)=0;
    virtual bool write(const int16_t*,size_t)=0;
};
std::unique_ptr<AudioStream> openRawAudio(const Audio&);
std::unique_ptr<AudioStream> openCodecAudio(const Audio&);
}
