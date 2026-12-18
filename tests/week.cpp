// SPDX-License-Identifier: MIT
// Seven days of unattended operation for each lighting configuration.
#include "tank.hpp"
#include <cassert>
#include <cstdio>

using namespace band;
int main() {
    for(int lux:{-1,0,400}) {
        Tank t;
        Climate c;
        c.sensors.lux=lux;
        int health=100,full=100,oxygen=100,load=0,minimum[3]={100,100,100};
        bool usedLamp=false;
        for(int n=0;n<7*86400*4;++n) {
            t.advance(.25f,c);
            if(n%240!=239) continue;
            assert(t.sane(1,t.album));
            usedLamp|=t.lamp;
            assert(t.day(c) || !t.lamp);
            for(auto f:t.state.stock) if(f.life==Life::Fish) {
                health=std::min(health,int(f.health));
                full=std::min(full,int(f.fullness));
            }
            for(int z=0;z<3;++z) minimum[z]=std::min(minimum[z],int(t.care.bed[z].plant));
            oxygen=std::min(oxygen,int(t.care.oxygen));
            load=std::max(load,int(t.care.dissolved));
        }
        assert(usedLamp==(lux==0));
        assert(t.count(Life::Fish)==8 && t.eco.hatched==2 && t.eco.discovered()==0x3cf);
        assert(health>=95 && full>10 && oxygen>=40 && load<65);
        assert(t.eco.trimmed && t.eco.meals && t.eco.cleaners[0].meals && t.eco.cleaners[1].meals);
        for(int value:minimum) assert(value>0);
        auto b=t.care.bed;
        std::printf("lux=%d fish=%d min-health=%d min-fullness=%d min-oxygen=%d max-load=%d "
                    "plants=%d/%d/%d min-plants=%d/%d/%d trims=%d hatched=%d meals=%d helpers=%d/%d\n",
                    lux,t.count(Life::Fish),health,full,oxygen,load,b[0].plant,b[1].plant,b[2].plant,
                    minimum[0],minimum[1],minimum[2],t.eco.trimmed,t.eco.hatched,t.eco.meals,
                    t.eco.cleaners[0].meals,t.eco.cleaners[1].meals);
    }
}
