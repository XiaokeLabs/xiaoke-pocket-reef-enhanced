// SPDX-License-Identifier: MIT
#pragma once
#include "ecosystem.hpp"
#include <cmath>

namespace band {
struct CleaningPass {
    struct Stroke { uint8_t x,y,endX,endY,cell; };
    struct Pose { float x=120,y=0;int target=-1;bool contact=false; };
    struct Pickup { uint16_t tick; uint8_t target,remaining; };
    std::array<Stroke,12> strokes{};
    // One zone owns at most 144 specks. Keep a bounded history within
    // the pass so browser frames can replay a confirmed pickup at its tick.
    std::array<Pickup,144> pickups{};
    unsigned pickupCount=0;
    void recordPickup(int target,int remaining) {
        pickups[pickupCount++%pickups.size()]={uint16_t(tick),uint8_t(target),uint8_t(remaining)};
    }
    int length=0,tick=0,removed=0,lastPickup=-100,lastSound=-100;
    int pickupX=0,pickupY=0;
    Deposits targets{};
    // Keep the movement short for one isolated stain. A dense wall needs
    // more time, while still leaving room for urgent care between areas.
    int duration() const {return std::min(8,3+length);}
    float startPhase=0;
    static constexpr int rate=100;
    static bool handles(Action a) {
        return a==Action::Wipe || a==Action::Vacuum || a==Action::Leaves;
    }
    void plan(const Deposits& map,Action action,int z,int only) {
        *this={};targets=map;
        if(action==Action::Wipe) {
            // Serpentine order skips clean glass. The short edge of each pass
            // starts just above the first speck and ends below the last one.
            for(int i=0;i<12;++i) {
                int tile=i/3%2?i/3*3+2-i%3:i;
                auto bits=map.glass[12*z+tile];
                if(!bits || (only>=0 && only!=tile)) continue;
                int top=240,bottom=0;
                for(int k=0;k<12;++k) if(bits&(1<<k)) {
                    int y=Deposits::speckY(tile,k);
                    top=std::min(top,y);bottom=std::max(bottom,y);
                }
                uint8_t x=Deposits::column(z,tile);
                strokes[length++]={x,uint8_t(top-5),x,uint8_t(bottom+5),uint8_t(tile)};
            }
        } else if(action==Action::Vacuum || action==Action::Leaves) {
            // One short pass per occupied ten-pixel stretch, never a blind
            // sweep across the bed. Reposition with the nozzle raised.
            const bool net=action==Action::Leaves;
            for(int i=z*80;i<(z+1)*80;i+=10) {
                int first=-1,last=-1;
                for(int x=i;x<i+10;++x) {
                    if(net?x%5!=2 || !map.leaves[x/5]:!map.bottom[x]) continue;
                    if(first<0) first=x;
                    last=x;
                }
                if(first<0) continue;
                const int y=net?199:202;
                strokes[length++]={uint8_t(std::max(0,first-3)),uint8_t(y),
                                   uint8_t(std::min(239,last+3)),uint8_t(y),0};
            }
        }
    }
    Pose position(float seconds) const {
        if(!length) return {};
        auto smooth=[](float f){f=std::clamp(f,0.f,1.f);return f*f*(3-2*f);};
        float u=(seconds-.8f)*length/(duration()-2.f);
        int i=std::clamp(int(u),0,length-1);
        const auto& s=strokes[i];
        if(u<0) return {float(s.x),s.y*smooth(seconds/.8f),i,false};
        if(u>=length) return {float(s.endX),s.endY*(1-smooth((seconds-duration()+1.2f)/1.1f)),i,false};
        float f=u-i;
        if(i && f<.36f) {
            const auto& prev=strokes[i-1];
            float p=smooth(f/.36f);
            return {prev.endX+(s.x-prev.endX)*p,prev.endY+(s.y-prev.endY)*p-40*p*(1-p),i,false};
        }
        float p=smooth(i?(f-.36f)/.64f:f);
        return {s.x+(s.endX-s.x)*p,s.y+(s.endY-s.y)*p,i,true};
    }
};
}
