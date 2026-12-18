// SPDX-License-Identifier: MIT
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdlib>

namespace band::march {
// The LCD build and the LAN player share a single copy in flash.
// 89 little-endian IMA steps, then 100 ms blocks of 800 mono samples.
// A block carries its starting predictor (s16) and index (u8).
inline constexpr uint8_t data[]={
#include "farewell_data.inc"
};
inline constexpr int blockSamples=800, stride=3+blockSamples/2, header=89*2;
inline constexpr int milliseconds=8200;
static_assert(sizeof(data)==header+stride*(milliseconds/100));

class Player {
public:
    // A frame can be held while drawing or saving. Once joined, only the
    // sample clock advances playback. A new queued performance wraps ms.
    void mix(int16_t* out,int count,int volume,int ms) {
        if(ms<0 || ms>=milliseconds || !volume) {position_=-1;return;}
        const int target=ms*8;
        const bool join=position_<0 || ms<lastMs_;
        lastMs_=ms;
        if(join) {
            position_=target-target%blockSamples;
            const auto* p=data+header+(position_/blockSamples)*stride;
            value_=int16_t(p[0]+256*p[1]);
            while(position_<target) decode();
            half_=false;
        }
        for(int i=0;i<count && (half_ || position_<milliseconds*8);++i) {
            if(!half_) {
                const int old=value_;
                decode();
                // Reconstruct the in-between 16 kHz sample.
                mid_=(old+value_)/2;
            }
            const int sample=(half_?value_:mid_)/16;
            out[i]=int16_t(std::clamp(int(out[i])+sample*volume/5,-32768,32767));
            half_=!half_;
        }
    }
private:
    void decode() {
        const int offset=position_%blockSamples;
        const auto* p=data+header+(position_/blockSamples)*stride;
        if(!offset) {
            value_=int16_t(p[0]+256*p[1]);
            index_=p[2];
        }
        const int nibble=(p[3+offset/2]>>(4*(offset&1)))&15;
        const int step=data[index_*2]+256*data[index_*2+1];
        const int delta=(step>>3)+((nibble&4)?step:0)+((nibble&2)?step>>1:0)+((nibble&1)?step>>2:0);
        value_=std::clamp(value_+((nibble&8)?-delta:delta),-32768,32767);
        const int mag=nibble&7;
        index_=std::clamp(index_+(mag<4?-1:2*(mag-3)),0,88);
        ++position_;
    }
    int position_=-1,lastMs_=-1,index_=0,value_=0,mid_=0;
    bool half_=false;
};
}
