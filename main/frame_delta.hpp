// SPDX-License-Identifier: MIT
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>

namespace band {
// Compare only while the producer owns both buffers. The transfer task
// receives coordinates, never a pointer to the next writable buffer.
template<int Width,int Height>
class FrameDelta {
    static constexpr int columns=16;
    static_assert(Width%columns==0 && Width/columns<=16);
    static constexpr unsigned all=(1u<<(Width/columns))-1;
    struct Region {uint8_t left,width;};
public:
    static constexpr int rows=8;
    static_assert(Height%rows==0 && Width<=255);
private:
    Region spans[Height/rows][2]{};
public:
    unsigned pixels=0;
    void compare(const uint16_t* next,const uint16_t* last) {
        pixels=0;
        for(int i=0;i<Height/rows;++i) {
            unsigned dirty=last?0:all;
            for(int y=i*rows;y<(i+1)*rows && dirty!=all;++y) {
                // One aligned comparison per candidate. Stop looking at a
                // tile as soon as a single RGB565 pixel differs.
                for(unsigned bits=all^dirty;bits;bits&=bits-1) {
                    const int col=__builtin_ctz(bits);
                    const int off=y*Width+col*columns;
                    if(std::memcmp(next+off,last+off,columns*sizeof(uint16_t))) dirty|=1u<<col;
                }
            }
            auto& line=spans[i];
            line[0]=line[1]={};
            if(!dirty) continue;
            const int lo=__builtin_ctz(dirty),hi=32-__builtin_clz(dirty);
            // Split only at a large untouched gap. Small gaps cost less
            // to send than opening many address windows on the panel.
            int mid=hi,resume=hi,gap=3;
            for(unsigned holes=((1u<<hi)-(1u<<lo))&~dirty;holes;) {
                const int start=__builtin_ctz(holes);
                const int size=__builtin_ctz(~(holes>>start));
                if(size>gap) {mid=start;resume=start+size;gap=size;}
                holes&=~((1u<<(start+size))-1);
            }
            line[0]={uint8_t(columns*lo),uint8_t(columns*(mid-lo))};
            line[1]={uint8_t(columns*resume),uint8_t(columns*(hi-resume))};
            pixels+=rows*(line[0].width+line[1].width);
        }
    }
    template<class Board>
    bool send(Board& board,const uint16_t* data) const {
        if(pixels==Width*Height) return board.presentRows(data,0,Height);
        for(int i=0;i<Height/rows;++i) for(auto span:spans[i])
            if(span.width && !board.presentWindow(data+i*rows*Width,span.left,i*rows,span.width,rows))
                return false;
        return true;
    }
};
}
