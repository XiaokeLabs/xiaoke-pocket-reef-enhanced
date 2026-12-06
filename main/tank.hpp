// SPDX-License-Identifier: MIT
#pragma once
#include "water.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace band {
enum class Life : uint8_t { Empty, Egg, Fish };
enum class Toy : uint8_t { Ball, Ring, Float };
enum class Sky : uint8_t { Unknown, Clear, Cloud, Rain, Snow, Fog, Storm };
struct Weather {
    Sky sky = Sky::Unknown;
    int temperature10 = 0;
    bool day = true;
    Wind wind{};
};
struct Sensors {
    int lux = -1;
    int temperature10 = -10000;
    int cameraLevel = -1; // uncalibrated relative brightness, 0..100
    int lightBias = 0; // right minus left brightness, -100..100
};
struct Climate {
    Weather weather{};
    Sensors sensors{};
    int lamp = 0; // 0 auto, 1 on, 2 off. The real light sensor takes precedence.
    bool hasTemperature() const { return sensors.temperature10 != -10000 || weather.sky != Sky::Unknown; }
    int temperature() const { return sensors.temperature10 != -10000 ? sensors.temperature10 : weather.temperature10; }
    bool lit() const {
        if (sensors.lux >= 0) return sensors.lux >= 200;
        if (sensors.cameraLevel >= 0) return sensors.cameraLevel >= 25;
        if (lamp) return lamp == 1;
        return weather.sky == Sky::Unknown || weather.day;
    }
};
struct Animal {
    Life life = Life::Empty;
    uint8_t fullness = 0, growth = 0, health = 100;
    uint16_t eggSeconds = 0, digestion = 0;
};
struct Save {
    uint32_t magic = 0x52424631;
    uint32_t seconds = 0;
    std::array<Animal,8> stock{};
    uint16_t breedingWait = 0;
    uint8_t waste = 0, toy = 0, lamp = 0, city = 0;
};
inline bool valid(const Save& s, int cities) {
    if (s.magic != Save{}.magic || s.city >= cities || s.toy > 2 || s.lamp > 2 || s.waste > 100) return false;
    for (const auto& a : s.stock)
        if (a.life > Life::Fish || a.growth > 100 || a.fullness > 100 || a.health > 100 ||
            (a.life==Life::Fish && a.health==0)) return false;
    return true;
}
struct Swimmer { float x=0, y=0, direction=1; };
struct Pellet { float x=0, y=0; bool active=false; };
struct Tank {
    Save state{};
    std::array<Swimmer,8> motion{};
    std::array<Pellet,6> food{};
    std::array<Pellet,8> droppings{};
    float toyX=118, toyY=148, toySpeed=0, elapsed=0, nextSecond=0;
    unsigned pushes=0;
    Water water{};
    float startled=0,beamBias=0;
    void splash() { startled=1.1f; }
    static constexpr int swimDepth[]={75,111,152,74,127,159,96,136};
    Tank() {
        constexpr int startX[]={153,63,42,57,174,139,119,194};
        constexpr int startGrowth[]={30,27,10,18,14,24};
        for (unsigned i=0;i<motion.size();++i)
            motion[i]={float(startX[i]),float(swimDepth[i]),i%2 ? -1.f : 1.f};
        for(unsigned i=0;i<std::size(startGrowth);++i) {
            state.stock[i]=fry();
            state.stock[i].growth=startGrowth[i];
        }
    }
    static Animal fry() { return {Life::Fish,60,8,100,0,0}; }
    int count(Life life) const {
        return std::count_if(state.stock.begin(),state.stock.end(),[life](const auto& a){return a.life==life;});
    }
    void feed() {
        if (count(Life::Empty)==int(state.stock.size())) {
            state.stock[0]=fry(); state.stock[1]=fry();
            return;
        }
        unsigned n=0;
        for (auto& p : food) if (!p.active && n<3) {
            p={float(65+((state.seconds*13+n*49)%112)),30.f,true}; ++n;
        }
    }
    void clean() { state.waste=0; droppings={}; }
    void changeToy() { state.toy=(state.toy+1)%3; toyX=120; toySpeed=18; }
    void second(const Climate& c) {
        ++state.seconds;
        if (state.breedingWait) --state.breedingWait;
        int parents=0;
        const bool extreme=c.hasTemperature() && (c.temperature()<100 || c.temperature()>340);
        for (auto& a : state.stock) {
            if (a.life==Life::Empty) continue;
            if (a.life==Life::Egg) {
                if (!extreme && c.lit() && ++a.eggSeconds>=75) a=fry();
                continue;
            }
            if (a.fullness && state.seconds%12==0) --a.fullness;
            if (a.digestion && --a.digestion==0) {
                const auto index=static_cast<size_t>(&a-state.stock.data());
                droppings[index]={motion[index].x-6*motion[index].direction,motion[index].y+4,true};
                state.waste=std::min(100,int(state.waste)+5);
                a.fullness=uint8_t(std::max(0,int(a.fullness)-4));
            }
            if (a.fullness>=35 && c.lit() && !extreme && state.seconds%5==0 && a.growth<100) ++a.growth;
            if (extreme || !a.fullness || state.waste>=85) {
                if (state.seconds%3==0 && --a.health==0) { a=Animal{}; continue; }
            } else if (state.seconds%8==0 && a.health<100) ++a.health;
            if (a.growth>=65 && a.fullness>=45 && a.health>=75) ++parents;
        }
        if (parents>=2 && !state.breedingWait && !extreme && c.lit() && state.waste<65) {
            for (auto& a:state.stock) if (a.life==Life::Empty) {
                a=Animal{}; a.life=Life::Egg; state.breedingWait=150;
                for (auto& p:state.stock) if (p.life==Life::Fish && p.growth>=65 && p.fullness>=45) p.fullness-=8;
                break;
            }
        }
        if (state.seconds%120==0 && state.waste) --state.waste;
    }
    void advance(float dt, const Climate& c) {
        elapsed+=dt; nextSecond+=dt;
        while (nextSecond>=1.f) { second(c); nextSecond-=1.f; }
        water.advance(c.weather.wind,elapsed,dt);
        startled=std::max(0.f,startled-dt);
        const int bias=c.sensors.lux<0 && c.sensors.cameraLevel>=0?c.sensors.lightBias:0;
        beamBias+=(bias-beamBias)*(1-std::exp(-dt));
        toyY=144+std::sin(elapsed*.82f)*4.f+water.strength*4*std::sin(water.heave);
        toyX=std::clamp(toyX+(toySpeed+water.drift*5)*dt,17.f,223.f);
        if ((toyX<=17 && toySpeed<0) || (toyX>=223 && toySpeed>0)) toySpeed*=-.7f;
        toySpeed*=std::exp(-1.2f*dt);
        for (auto& p:food) if (p.active) {
            p.x=std::clamp(p.x+water.drift*(1-p.y/235.f)*19*dt,8.f,232.f);
            p.y+=11*dt;
            if (p.y>202) {p.active=false; state.waste=std::min(100,int(state.waste)+1);}
        }
        for (auto& p:droppings) if (p.active) {
            p.y+=8*dt;
            if (p.y>=206) p.active=false;
        }
        for (unsigned i=0;i<motion.size();++i) {
            auto& a=state.stock[i]; if (a.life!=Life::Fish) continue;
            auto& m=motion[i];
            float tx=m.x+m.direction*28, ty=swimDepth[i]+8*std::sin(elapsed*.34f+i*2);
            // Only one swimmer visits the toy at a time. The others keep their
            // midwater and near-bottom courses, even when the toy is stationary.
            ty+=water.strength*std::max(0,155-swimDepth[i])*.40f;
            if(!c.lit()) ty+=10; // settle nearer the reef in dim light
            bool playing=(unsigned(elapsed/7)+1)%motion.size()==i;
            if (playing) {tx=toyX; ty=toyY;}
            else if(c.lit() && std::abs(beamBias)>18 && (unsigned(elapsed/6)+i)%3==0) {
                // A few fish investigate the illuminated patch; food still wins.
                tx=122+beamBias*.85f+10*std::sin(elapsed*.56f+i);
                ty-=8*(1-water.strength);
            }
            Pellet* nearest=nullptr;
            float distance=10000;
            for (auto& p:food) if (p.active && a.fullness<96) {
                float d=std::abs(p.x-m.x)+std::abs(p.y-m.y);
                if (d<distance) {distance=d;nearest=&p;}
            }
            if (nearest) {
                tx=nearest->x; ty=nearest->y;
                if (std::abs(tx-m.x)<10 && std::abs(ty-m.y)<8) {
                    nearest->active=false; a.fullness=std::min(100,int(a.fullness)+18);
                    if (!a.digestion) a.digestion=24;
                }
            } else if (playing && std::abs(tx-m.x)<13 && std::abs(ty-m.y)<11) {
                if (std::abs(toySpeed)<15) {toySpeed=46*m.direction;++pushes;}
            }
            float speed=nearest?39:playing?26:13+int(i*7%10);
            if(startled>.35f) {
                tx=m.x+(m.x<120?-27:27);
                ty=std::min(190.f,m.y+21);
                speed=36;
            } else if(!nearest && !playing && !c.lit()) speed*=.72f;
            float dx=tx-m.x;
            if (std::abs(dx)>1) m.direction=dx>0?1.f:-1.f;
            m.x=std::clamp(m.x+std::clamp(dx,-speed*dt,speed*dt),24.f,216.f);
            m.y=std::clamp(m.y+std::clamp(ty-m.y,-speed*dt,speed*dt),34.f,201.f);
            if (m.x<=24) m.direction=1;
            if (m.x>=216) m.direction=-1;
        }
    }
};
}
