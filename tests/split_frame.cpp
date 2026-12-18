// SPDX-License-Identifier: MIT
#include "frame_scene.hpp"
#include <cassert>
#include <cstdio>
#include <thread>

using namespace band;

// Use the same RGB565 buffer as the panel. A glow may cross a strip
// boundary but must not raise the black level of the rest of the water.
static void fluorescentStrokes() {
    static std::array<uint16_t,reef::W*reef::H> pixels{};
    Art art(pixels.data());
    auto at=[&](int x,int y){return pixels[y*reef::W+x];};
    constexpr auto hue=rgb(67,225,255);
    art.pen.glowLine(20,96,110,96,hue,1.12f);
    const auto core=at(60,96),edge=at(60,95);
    assert((core>>11)>(hue>>11) && (core&31)==31);
    assert(edge && edge==at(60,97) && (edge&31)<(core&31));
    assert(at(60,94) && at(60,94)==at(60,98) && (at(60,94)&31)<(edge&31));
    assert(!at(60,93) && !at(60,99));
    art.pen.glowLine(20,95,110,95,hue,1.12f);
    assert(at(60,96)==core);
    art.pen.shadeStage(98,204);
    assert(at(60,96)==core && !at(60,130));

    for(int kind:{int(mantaKind),int(jellyKind)}) {
        int near=0;
        for(float z:{0.f,1.f}) {
            pixels.fill(0);
            Swimmer m{120,120,1};m.z=z;m.finPhase=.8f;
            auto f=Tank::fry();f.growth=88;
            Gene g;g.shape=kind;art.neon=true;
            animal(art,m,f,g);
            int bright=0,peak=0;
            for(auto c:pixels) {
                const int luma=(2*(c>>11)+3*(c>>5&63)+(c&31));
                peak=std::max(peak,luma);
                bright+=luma>180;
            }
            assert(peak>210 && bright>45 && !at(60,60));
            if(!z)near=bright;
            else assert(bright<near);
        }
    }
}

// Simulate the same three performers in full-frame and low-memory strips.
// Exercise every pose at both extremes of the calibration range.
static void fluorescentBand() {
    using Image=std::array<Color,reef::W*reef::H>;
    static Image full,strips;
    for(int margin:{0,20}) {
        const int shift=bottomLift(margin);
        for(int phase=0;phase<512;++phase) {
            full.fill(0);strips.fill(0);
            auto paint=[&](Color* data,int y,int rows) {
                Art art(data,y,rows);
                art.neon=art.wire=true;
                if(margin) art.pen.inset(margin);
                dancers(art,phase,shift,true);
            };
            paint(full.data(),0,reef::H);
            for(int y=0;y<reef::H;y+=12) paint(strips.data()+y*reef::W,y,12);
            assert(full==strips);
            int light[3]={};
            for(int y=0;y<reef::H;++y) for(int x=0;x<reef::W;++x) {
                const auto c=full[y*reef::W+x];
                if(!c) continue;
                assert(x>=margin && x<reef::W-margin && y>=98 && y<204);
                light[x/80]+=((c>>11)+(c>>5&63)+(c&31))>75;
            }
            for(int count:light) assert(count>=60);
        }
    }
    std::puts("PASS luminous band, 512 phases, full and inset views, 12-row strip parity");
}

int main() {
    fluorescentStrokes();
    fluorescentBand();
    Tank t;
    Climate c;
    NetworkView net;
    UI ui;
    ui.page=Page::Tank;
    assert(t.fishGroup(3));
    t.lagoon.shoal.seedOnce(297);
    for(int i=0;i<8;++i) {
        auto& fish=t.state.stock[i];
        fish=Tank::fry();fish.growth=88;fish.fullness=42;
        t.eco.genes[i]={uint16_t(i+1),0,0,uint8_t(i),uint8_t(i)};
        t.diary(i+1);
    }
    t.restorePositions();
    for(auto& age:t.lagoon.shoal.age)age=Shoal::adult;
    static std::array<uint16_t,reef::W*reef::H> plain,dual;
    for(int k=0;k<1024;++k) {
        if(k==512) {t.eco.genes[6].shape=mantaKind;t.eco.genes[7].shape=jellyKind;}
        const int m=(k/3)%21;
        ui.prismView={uint8_t(k%3),uint8_t(m),int8_t(k%2?m:-m),int8_t(k%4<2?m:-m)};
        ui.controls.touch=k&1;
        t.eco.theme=k%4;t.eco.setNeon(k>=512 && k%8!=7);
        if(k%121==0)t.feed();
        if(k%89==0)t.splash(167,155);
        c.weather.sky=k%2?Sky::Clear:Sky::Rain;
        t.advance(.05f,c);
        plain.fill(0);dual.fill(0);
        frame(plain.data(),t,c,net,ui,k,0,reef::H);
        const FrameScene scene{dual.data(),t,c,net,ui,k};
        const int first=scene.split();
        assert(first>0 && first<reef::H);
        std::thread other([&]{scene.draw(first,reef::H-first);});
        scene.draw(0,first);
        other.join();
        if(dual!=plain) {
            auto at=std::mismatch(dual.begin(),dual.end(),plain.begin()).first-dual.begin();
            std::fprintf(stderr,"frame %d pixel %zu split %d\n",k,size_t(at),first);
            return 1;
        }
    }
    std::puts("PASS 1024 concurrent classic and cyber frames match all 58982400 pixels");
}
