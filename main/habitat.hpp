// SPDX-License-Identifier: MIT
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>

namespace band {
enum class Action : uint8_t {
    Idle, Feed, Nursery, Light, Heat, Cool, Air, Filter, Rinse, Vacuum,
    Exchange, Refill, Wipe, Trim, Leaves, Settle, Rescue, Total
};
inline const char* actionName(Action a) {
    constexpr const char* names[]={"巡视","分层投喂","幼鱼细粮","开启补光灯","加热水体","风扇降温","增氧",
        "循环过滤","清洗滤棉","吸底清污","局部换水","补充水位","擦拭缸壁","修剪水草","捞出落叶","安静休养","接入新鱼"};
    static_assert(std::size(names)==int(Action::Total));
    return names[int(a)];
}
struct Event {
    uint32_t at=0;
    Action action=Action::Idle;
    uint8_t zone=0, before=0, after=0;
};
struct Bed {
    uint8_t plant=45, film=0, dirt=0, leaves=0;
};
struct Resident {
    uint8_t design=0, stress=0, lineage=0;
    uint16_t settling=0;
};
struct Habitat {
    uint32_t magic=0x48414231;
    int16_t water10=250;
    uint8_t automatic=1, oxygen=90, level=100, clog=0, dissolved=0;
    uint8_t shell=0, found=0, gardenX=118, decor=0;
    std::array<Bed,3> bed{{{36},{12},{62}}};
    std::array<Resident,8> fish{};
    std::array<Event,8> log{};
    uint16_t mealWait=0, rest=0;
    uint8_t cursor=0,bank=0,hasAlbum=0;
    bool valid() const {
        if(magic!=Habitat{}.magic || water10<0 || water10>500 || automatic>1 || oxygen>100 ||
           level>100 || clog>100 || dissolved>100 || cursor>=log.size() || bank>1 || hasAlbum>1 || shell>2 || decor>2 ||
           gardenX<45 || gardenX>175 || mealWait>90 || rest>300) return false;
        for(auto b:bed) if(b.plant>100 || b.film>100 || b.dirt>100 || b.leaves>100) return false;
        for(auto f:fish) if(f.design>4 || f.stress>100 || f.lineage>8 || f.settling>300) return false;
        for(auto e:log) if(e.action>=Action::Total || e.zone>=8) return false;
        return true;
    }
};
// Handwriting persists its width, while a sketch saves only the tier.
inline constexpr std::array<uint8_t,6> creativeWidths{38,43,47,50,55,60};
inline constexpr std::array<uint8_t,6> fishWidths{34,39,42,45,50,54};
inline constexpr float fishScale=.9f;
struct Point {uint8_t x=0,y=0,ink=0;}; // low 3 bits = colour, high bit = pen down at a new stroke
struct Sketch {
    char name[25]{};
    uint8_t size=0;
    std::array<Point,96> path{};
    unsigned scaleIndex() const {return (path[0].ink>>3)&15;}
    struct Fit { float x,y,scale; };
    Fit fit(int growth) const {
        constexpr float legacy[]={1.f,.78f,1.22f};
        const auto tier=scaleIndex();
        const float ageScale=(32+growth*.14f)/46.f;
        if(tier<3) return {127,127,46.f*fishScale*ageScale*legacy[tier]/255.f};
        int left=255,right=0,top=255,bottom=0;
        for(unsigned i=0;i<size;++i) {
            left=std::min(left,int(path[i].x));right=std::max(right,int(path[i].x));
            top=std::min(top,int(path[i].y));bottom=std::max(bottom,int(path[i].y));
        }
        const float extent=std::max({1.f,float(right-left),(bottom-top)*.66f});
        return {(left+right)*.5f,(top+bottom)*.5f,(fishWidths[tier-3]*ageScale-2)/extent};
    }
    bool valid() const {
        if(size<2 || size>path.size() || !name[0] || !std::memchr(name,0,sizeof(name)) || !(path[0].ink&128)) return false;
        if(scaleIndex()>=3+fishWidths.size()) return false;
        for(unsigned i=1;i<size;++i) if(path[i].ink&0x78) return false;
        return true;
    }
};
struct Album {
    std::array<Sketch,4> drawings{};
    bool valid() const {
        for(const auto& d:drawings) if(d.size && !d.valid()) return false;
        return true;
    }
};
struct Job {
    Action action=Action::Idle;
    uint8_t zone=0, age=0, before=0;
    int8_t tile=-1;
};
}
