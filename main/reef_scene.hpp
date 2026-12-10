#pragma once
#include "drawing.hpp"
#include "reef_plates.hpp"
#include "tank.hpp"

namespace band {
inline void seabed(Art& a) {
    // Row-major runs cover the lower water and sand from y=116 through 208.
    if(a.pen.bottom()<=116 || a.pen.top()>=209) return;
    int offset=116*reef::W;
    for(size_t i=0;i<std::size(plates::seabed) && offset<a.pen.bottom()*reef::W;i+=2) {
        a.pen.fillRun(offset,plates::seabed[i],plates::seabed[i+1]);
        offset+=plates::seabed[i];
    }
}

inline void kelp(Art& a,float t,const Water& water) {
    // Each ribbon turns toward the light as the current bends its tip.
    struct Blade { int x,height,lean; float width; };
    constexpr Blade blades[]={{217,57,-9,2.8f},{224,76,5,3.9f},{229,40,-5,2.5f},
                              {236,65,6,3.8f},{212,39,-8,2.6f},{63,24,-4,2.f},{58,21,3,2.f}};
    for(const auto& blade:blades) {
        const float phase=std::sin(t*.78f+blade.x*.04f+water.strength*std::sin(water.heave));
        float prevX=blade.x,prevEdge=0;
        for(int h=0;h<blade.height;++h) {
            const float f=float(h)/blade.height;
            const float bend=std::sin(f*7+phase+blade.x*.32f);
            const float width=(.6f+blade.width*std::sin(f*3.14159f))*(.8f+.2f*bend);
            const float x=blade.x+blade.lean*f+bend*f*(5+5*water.strength)+water.drift*f*f*10;
            const int y=199-h;
            a.line(prevX-prevEdge,y+1,x-width,y,rgb(28,119,98),1.5f);
            a.rect(int(x-width),y,std::max(1,int(x+width)-int(x-width)),1,
                   reef::mix(rgb(43,187,118),rgb(147,248,129),int(128+95*bend)));
            a.pen.drawPixel(int(x+width),y,rgb(167,255,169),205);
            prevX=x;prevEdge=width;
        }
    }
}

inline void bubbles(Art& a,float t,const Water& water) {
    for(int i=0;i<18;++i) {
        const int height=155;
        const float rise=std::fmod(i*41+t*(8+i%4*1.8f),float(height));
        const int source=i%3==0?19:i%3==1?106:207;
        const int x=source+(i*17)%29-14+int(3*std::sin(rise*.066f+i)+water.drift*rise*.18f);
        const int y=191-int(rise),r=1+(i*7)%4;
        a.pen.drawCircle(x,y,r,rgb(40,156,223));
        a.pen.drawPixel(x-1,y-r,prism::ice);
        if(r>2) {
            a.pen.drawPixel(x-2,y-r+1,rgb(163,246,255));
            a.pen.drawPixel(x+1,y+r-1,rgb(67,205,255));
        }
    }
}

inline void animal(Art& a,const Swimmer& m,const Animal& fish,int species,float t) {
    const int tier=std::min(3,int(fish.growth)/25);
    const float wag=std::sin(t*6+species);
    const int pose=wag<-.39f?0:wag>.39f?2:1;
    const auto sprite=plates::fishPoses[(species*4+tier)*3+pose];
    const auto* palette=plates::fishPalette+species*64;
    const int dir=m.direction>0?1:-1;
    const int cx=int(m.x),cy=int(m.y+std::sin(t*2+species)*1.5f);
    const int top=cy-sprite.height/2;
    for(int y=std::max(top,a.pen.top());y<std::min(top+sprite.height,a.pen.bottom());++y) {
        const auto* src=plates::fishPixels+sprite.offset+(y-top)*sprite.width;
        for(int dx=0;dx<sprite.width;++dx) {
            const unsigned pixel=*src++;
            if(pixel) a.pen.drawPixel(cx+dir*(dx-sprite.width/2),y,palette[pixel&63],(pixel>>6)*85);
        }
    }
    if(fish.health<35) a.line(cx-2,cy-sprite.height/2,cx+2,cy-sprite.height/2,rgb(255,207,209),2);
}
}
