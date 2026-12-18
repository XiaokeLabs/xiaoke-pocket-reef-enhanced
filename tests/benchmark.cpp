// SPDX-License-Identifier: MIT
// Compare builds on one host using thread CPU time. No LCD, radio or I2S timing.
#include "screen.hpp"
#include "play.hpp"
#include <cstdio>
#include <cstdlib>
#include <ctime>

using namespace band;

static uint64_t cpu() {
    timespec s{};
    if(clock_gettime(CLOCK_THREAD_CPUTIME_ID,&s)) std::abort();
    return s.tv_sec*1000000000ull+s.tv_nsec;
}

static Color pixels[240*240];
static volatile unsigned sink;

// Freeze pose inputs to isolate rendering cost from steering and activity.
static void scenes() {
    UI ui;NetworkView net;Climate c;
    c.weather.sky=Sky::Rain;
    Tank t;
    t.setAuto(false);
    for(int i=0;i<8;++i) {
        auto& a=t.state.stock[i];a=Tank::fry();a.growth=80;a.fullness=43;
        t.eco.genes[i].shape=i;
        t.motion[i].x=27+(i%4)*56;t.motion[i].y=73+92*(i/4);
    }
    t.fishGroup(3);
    for(auto& age:t.lagoon.shoal.age) age=Shoal::adult;
    t.restorePositions();
    t.illuminated=true;
    constexpr int frames=600;
    for(int mode=0;mode<3;++mode) {
        uint64_t total=0;
        uint32_t digest=2166136261u;
        for(int k=0;k<frames;++k) {
            t.elapsed=k*.033f;
            t.lightLevel=.4f+.6f*(k%53)/52.f;t.eco.theme=k%4;
            for(int i=0;i<8;++i) {
                auto& m=t.motion[i];m.z=((i*39+k)%100)*.01f;
                m.finPhase=k*.07f+i;m.turn=std::sin(i+k*.031f);
            }
            t.water.strength=.4f;t.water.heave=k*.025f;
            const int rows=mode==2?40:240;
            const auto before=cpu();
            if(mode) {
                for(int y=0;y<240;y+=rows) frame(pixels+y*240,t,c,net,ui,k%512,y,rows);
            } else {
                Art a(pixels);
                seabed(a,0,43);
                for(auto layer:{ReefLayer::Back,ReefLayer::Rocks,ReefLayer::Front})
                    landscape(a,t,0,0,layer);
            }
            total+=cpu()-before;
            for(auto v:pixels) digest=(digest^v)*16777619;
        }
        std::printf("%08x %.3f ",unsigned(digest),total/1000.0/frames);
    }
}

// Eight residents, twelve minnows, taps, full LAN replies and 16 kHz audio.
static double load(int rows,int count) {
    UI ui;NetworkView net;Climate climate;SoundLog log;TankSpeaker speaker;
    Live live{ui,net,climate,log,0,-1,[](int){return true;}};
    char out[play::replyLimit];
    int16_t pcm[160]={};
    Tank tank;tank.setAuto(false);tank.fishGroup(3);
    for(auto& a:tank.state.stock) {a=Tank::fry();a.growth=81;a.fullness=43;}
    for(auto& age:tank.lagoon.shoal.age) age=Shoal::adult;
    for(int i=0;i<8;++i) tank.eco.genes[i].shape=i;
    for(int i=0;i<25;++i) tank.advance(.033f,climate);
    const auto start=cpu();
    for(int n=0;n<count;++n) {
        tank.advance(.033f,climate);
        if(n%97==0) tank.splash(165,97);
        if(rows) {
            for(int y=0;y<240;y+=rows) frame(pixels+240*y,tank,climate,net,ui,n%512,y,rows);
            if(n%4==0) {
                live.now+=132;
                if(!play::describe(tank,out,sizeof(out),&live)) std::abort();
                sink+=std::strlen(out);
            }
            for(int i=0;i<3;i++) {
                speaker.render(pcm,160,4,.6f,Sky::Rain,Sound::Silent,false,2,(n*30+10*i)%8200);
                sink+=pcm[n%160];
            }
            sink+=pixels[(n*191)%57600];
        }
        sink+=int(100*tank.motion[n%8].x)+int(tank.activity[n%8]);
    }
    return (cpu()-start)/1000.0/count;
}

// Compare cold and unchanged state requests at the same point in a full tank.
static double details(bool same) {
    UI ui;NetworkView net;Climate climate;SoundLog log;
    Live live{ui,net,climate,log,0,-1,[](int){return true;}};
    char out[play::replyLimit],key[17]{};
    Tank t;t.fishGroup(3);
    for(int i=0;i<8;++i) {
        t.state.stock[i]=Tank::fry();
        t.eco.genes[i].shape=i;
        t.diary(t.eco.genes[i].id);
    }
    if(!play::describe(t,out,sizeof(out),&live,"0"))std::abort();
    const auto* startKey=std::strstr(out,",\"basis\":\"");
    if(!startKey)std::abort();
    std::memcpy(key,startKey+10,16);
    const auto begin=cpu();
    constexpr int count=4096;
    for(int n=0;n<count;++n) {
        live.now+=33;
        t.motion[0].x=40+n%160;
        if(!play::describe(t,out,sizeof(out),&live,same?key:"0")) std::abort();
        sink+=std::strlen(out);
    }
    if((std::strstr(out,"\"details\":{")!=nullptr)==same) std::abort();
    return (cpu()-begin)/1000.0/count;
}

int main() {
    std::puts("reef_hash reef_us frame_hash frame_us strips_hash strips_us logic_us mix_full_us mix_strips_us tank_B snapshot_B cold_us hit_us");
    scenes();
    const double logic=load(0,50000),full=load(240,1600),strips=load(40,1000);
    std::printf("%.3f %.3f %.3f %zu %zu %.3f %.3f\n",logic,full,strips,sizeof(Tank),sizeof(Snapshot),details(false),details(true));
}
