// SPDX-License-Identifier: MIT
#pragma once
#include "habitat.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace band {

inline constexpr int textCharacters=6, textBytes=textCharacters*4;
inline constexpr int textWidthLimit=108, textHeightLimit=26;
inline constexpr int textMaskLimit=(textWidthLimit*textHeightLimit+3)/4;

inline bool validText(std::string_view text) {
    if(text.empty() || text.size()>textBytes) return false;
    int count=0;
    bool visible=false;
    for(size_t i=0;i<text.size();) {
        const unsigned lead=uint8_t(text[i++]);
        const int extra=lead<0x80?0:lead<0xc2?-1:lead<0xe0?1:lead<0xf0?2:lead<=0xf4?3:-1;
        if(extra<0 || i+extra>text.size() || ++count>textCharacters) return false;
        unsigned code=extra?lead&(0x7f>>(extra+1)):lead;
        for(int j=0;j<extra;++j) {
            const unsigned byte=uint8_t(text[i++]);
            if((byte&0xc0)!=0x80) return false;
            code=(code<<6)|(byte&63);
        }
        constexpr unsigned minimum[]={0,0x80,0x800,0x10000};
        if(code<minimum[extra] || code<32 || (code>=0x7f && code<0xa0) ||
           (code>=0xd800 && code<=0xdfff) || code>0x10ffff ||
           (code>=0x202a && code<=0x202e) || (code>=0x2066 && code<=0x2069)) return false;
        visible|=code!=' ';
    }
    return visible;
}

struct FloatingText {
    uint32_t id=0;
    uint8_t length=0,width=0,height=0;
    uint8_t size=0,color=0,style=0,font=0,layout=0;
    std::array<char,textBytes> content{};
    // Typed text uses a native two-bit mask. Handwriting stores a count
    // followed by three-byte stroke points in the same saved payload.
    std::array<uint8_t,textMaskLimit> mask{};

    size_t bytes() const {return (size_t(width)*height+3)/4;}
    std::string_view text() const {return {content.data(),length};}
    static constexpr uint8_t handwriting=2,maxHandHeight=60,maxHandPoints=96;
    bool handwritten() const {return font==handwriting;}
    unsigned pointCount() const {return mask[0];}
    Point point(unsigned i) const {
        const auto* p=mask.data()+1+i*3;
        return {p[0],p[1],p[2]};
    }
    bool valid() const {
        if(length>content.size() || !width || !height || color>=6 || style>=4 || !validText(text())) return false;
        if(handwritten()) {
            if(size>=creativeWidths.size() || width!=creativeWidths[size] || height<3 || height>maxHandHeight ||
               style || layout || pointCount()<2 || pointCount()>maxHandPoints || !(point(0).ink&128)) return false;
            for(unsigned i=0;i<pointCount();++i) if(point(i).ink&0x78) return false;
            return true;
        }
        if(width>textWidthLimit || height>textHeightLimit || size>=3 || font>=2 || layout>=3) return false;
        const auto end=mask.begin()+bytes();
        const unsigned used=(width*height)%4;
        if(used && (end[-1]&((1u<<(8-2*used))-1))) return false;
        return std::any_of(mask.begin(),end,[](uint8_t data){return data!=0;});
    }
    unsigned coverage(int x,int y) const {
        if(x<0 || x>=width || y<0 || y>=height) return 0;
        const unsigned pixel=y*width+x;
        return (mask[pixel/4]>>(6-2*(pixel%4)))&3;
    }
};

struct TextCollection {
    uint32_t sequence=0;
    std::array<FloatingText,3> items{};
    bool valid() const {
        for(size_t i=0;i<items.size();++i) {
            const auto& item=items[i];
            if(!item.id) continue;
            if(!item.valid()) return false;
            for(size_t j=0;j<i;++j) if(items[j].id==item.id) return false;
        }
        return true;
    }
    uint32_t nextId() {
        do {
            if(++sequence==0) ++sequence;
        } while(std::any_of(items.begin(),items.end(),[&](const auto& item){return item.id==sequence;}));
        return sequence;
    }
};

struct TextPosition { float x,y; };
inline TextPosition textPosition(const FloatingText& text,int slot,float time,int margin=0,int lift=0) {
    const float spread=(240-2*margin-text.width)/2.f-4;
    const float bob=std::sin(time*.48f+slot*1.63f);
    const float travel=std::sin(time*(.18f+slot*.025f)+slot*2.1f);
    const float y=66+margin+(104-margin-lift)*(slot+.5f)/3+4*bob;
    const float half=text.height*.5f;
    return {120+spread*travel, text.handwritten()?std::clamp(y,36+margin+half,201-lift-half):y};
}
}
