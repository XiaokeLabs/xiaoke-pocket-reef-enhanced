// SPDX-License-Identifier: MIT
// One clock and one game for all test pages. A second viewer must not make
// the tank age faster. Test-only inputs stand in for local controls and audio.
#include "play.hpp"
#include <chrono>
#include <iostream>
#include <string>

int main() {
    using namespace band;
    using Clock=std::chrono::steady_clock;
    Tank tank;
    tank.eco.plants[1].cells[4]=7;
    tank.eco.plants[1].cells[5]=9;
    tank.care.bed[1].film=16;
    tank.restorePositions();
    tank.addDirt(42,5);tank.addDirt(71,5);tank.addDirt(198,5);
    tank.deposits.shed(tank.care,183);
    tank.care.dissolved=12;
    UI ui;ui.micReady=true;
    static NetworkView net;
    net.custom=true;std::strcpy(net.customName,"港湾");
    net.weather={Sky::Rain,227,true,{3,5,270}};
    Climate climate{net.weather,{335,241,57,-13},0};
    SoundLog audio;
    Live live{ui,net,climate,audio,0,-1,[](int id){net.city=id;return true;}};
    auto epoch=Clock::now();
    uint32_t last=0;
    bool scriptedClock=false;
    uint64_t clockOffset=0;
    std::string line;
    while(std::getline(std::cin,line)) {
        if(line=="@settle") {
            Tank test;test.setAuto(false);test.care.fish[0].stress=78;
            test.diary(test.eco.genes[0].id);
            if(!test.start(Action::Settle,0)) return 1;
            std::cout<<"["<<test.eco.genes[0].id;
            for(int second=1;second<=8;++second) {
                for(int tick=0;tick<32;++tick)test.advance(1.f/32,{});
                if(second<7) continue;
                char out[play::replyLimit];
                if(!play::describe(test,out,sizeof(out),&live)) return 1;
                std::cout<<","<<out;
            }
            std::cout<<"]"<<std::endl;
            continue;
        }
        if(line=="@visit") {
            Tank test;test.setAuto(false);test.fishGroup(1);
            test.eco.places[3]={185,177};
            auto view=live;
            int sample=0;
            for(int n=1;n<=32*135 && sample<4;++n) {
                test.advance(1.f/32,{});
                const auto& v=test.visit;
                if(sample<3 ? (!v.count || int(v.phase)!=sample) : v.count!=0) continue;
                if(!sample)std::cout<<"["<<int(v.slots[0]);
                view.now=live.now+n*1000/32;
                char out[play::replyLimit];
                if(!play::describe(test,out,sizeof(out),&view))return 1;
                std::cout<<","<<out;
                ++sample;
            }
            if(sample!=4)return 1;
            std::cout<<"]"<<std::endl;
            continue;
        }
        if(line=="@paces") {
            Tank test;test.setAuto(false);test.setToyEnabled(false);
            test.state.stock={};test.state.stock[0]=Tank::fry();
            test.state.stock[0].growth=90;test.state.stock[0].fullness=30;
            test.eco.genes[0].temper=uint8_t(Temper::School);
            test.motion[0]={66,103,1};
            test.fishGroup(3);test.moveSchool(.001f);
            test.hunts[0]={0,test.eco.genes[0].id};
            auto view=live;
            std::cout<<"[";
            for(int n=0;n<24;++n) {
                for(int k=0;k<4;++k)test.advance(1.f/32,{});
                view.now+=125;
                char out[play::replyLimit];
                if(!play::describe(test,out,sizeof(out),&view))return 1;
                if(n)std::cout<<",";
                std::cout<<out;
            }
            std::cout<<"]"<<std::endl;
            continue;
        }
        if(line=="@suction" || line=="@doubleSuction") {
            // Independent live packets for the interpolation checks. Do not
            // disturb the two browsers already watching the free school.
            Tank test;test.setAuto(false);test.fishGroup(3);
            test.state.stock[0].growth=100;test.state.stock[0].fullness=34;
            test.hunts[0]={1,test.eco.genes[0].id};
            test.motion[0]={75,118,1};test.school[1]={98,118,-1};
            if(line=="@doubleSuction") {
                test.state.stock[1].growth=100;test.state.stock[1].fullness=76;
                test.hunts[1]={2,test.eco.genes[1].id};test.motion[1]={174,89,-1};
                const auto mouth=test.lipAt(1,test.motion[1]);
                test.school[2]={174+mouth.dx,89+mouth.dy,1};
            }
            auto view=live;
            std::cout<<"[";
            for(int n=0;n<3;++n) {
                if(n) {
                    test.advance(n==1?.46f:.22f,climate);
                    view.now+=n==1?460:220;
                    std::cout<<",";
                }
                char out[play::replyLimit];
                if(!play::describe(test,out,sizeof(out),&view))return 1;
                std::cout<<out;
                if(!n)test.mouthContact(0);
            }
            std::cout<<"]"<<std::endl;
            continue;
        }
        if(line=="@lastFish") {
            scriptedClock=true;
            tank=Tank{};tank.setAuto(false);tank.fishGroup(3);
            auto& school=tank.lagoon.shoal;
            school.age={};school.age[1]=Shoal::adult;school.caught=7;
            tank.state.stock[0].growth=100;tank.state.stock[0].fullness=34;
            tank.hunts[0]={1,tank.eco.genes[0].id};
            tank.motion[0]={75,118,1};tank.school[1]={98,118,-1};
            tank.mouthContact(0);
            std::cout<<(tank.hunts[0].intake?"ok":"miss")<<std::endl;
            continue;
        }
        if(line=="@nursery") {
            scriptedClock=true;
            tank=Tank{};tank.setAuto(false);tank.fishGroup(1);
            std::cout<<"ok"<<std::endl;
            continue;
        }
        if(line=="@shoal") {
            scriptedClock=true;
            tank=Tank{};
            tank.setAuto(false);tank.state.stock={};
            tank.fishGroup(1);
            for(int i=8;i<12;++i) tank.lagoon.shoal.age[i]=11+(i-8)*15;
            tank.advance(.04f,climate);
            std::cout<<"ok"<<std::endl;
            continue;
        }
        if(line=="@encounter") {
            scriptedClock=true;
            tank=Tank{};
            tank.setAuto(false);tank.state.stock={};
            for(int i:{0,3}) {
                tank.state.stock[i]=Tank::fry();
                tank.eco.genes[i].temper=uint8_t(Temper::School);
            }
            tank.motion[0]={108,67,1};tank.motion[3]={127,83,-1};
            std::cout<<"ok"<<std::endl;
            continue;
        }
        if(line=="@manual") {
            scriptedClock=true;
            tank=Tank{};
            tank.setAuto(false);
            tank.care.water10=225;tank.care.oxygen=55;tank.care.dissolved=75;
            tank.care.clog=85;tank.care.level=80;
            tank.care.bed[0].film=18;tank.care.bed[1].film=15;tank.care.bed[2].film=20;
            tank.restorePositions();
            for(int x:{42,118,199}) {tank.addDirt(x,6);tank.deposits.shed(tank.care,x);}
            std::cout<<"ok"<<std::endl;
            continue;
        }
        const bool advance=line.rfind("@advance,",0)==0;
        const uint32_t now=scriptedClock?(advance?last+std::stoi(line.substr(9)):last):
            std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-epoch).count();
        climate.lamp=tank.state.lamp;
        while(last!=now) {
            uint32_t step=std::min(40u,now-last);
            tank.musicPaused=live.followingMusic(tank);tank.advance(step*.001f,climate);
            last+=step;
            if(tank.cue!=Action::Idle) {
                const auto action=tank.nextCue();
                if(live.gain(tank)) audio.add(last+clockOffset,soundFor(action));
            }
        }
        if(line=="@year" || line=="@decade") {
            const bool decade=line=="@decade";
            const unsigned days=decade?3650:365;
            tank.state.seconds=days*86400u;
            tank.eco.completedDays=days;tank.eco.meals=decade?539130:145816;
            tank.eco.cleaners[1].meals=decade?703650:70270;
            tank.shells=days;
            if(decade) tank.eco.genes[0].generation=255;
            clockOffset=uint64_t(tank.state.seconds)*1000;
            std::cout<<"ok"<<std::endl;
            continue;
        }
        live.now=now+clockOffset;
        if(advance || line=="@warm") {
            if(line=="@warm") tank.care.water10=282;
            std::cout<<"ok"<<std::endl;
        } else if(line=="state" || line.rfind("state,",0)==0) {
            char out[play::replyLimit];
            if(!play::describe(tank,out,sizeof(out),&live,line.size()>6?line.c_str()+6:nullptr)) return 1;
            std::cout<<out<<std::endl;
        } else if(line.rfind("@perform,",0)==0 || line=="@external" || line=="@quiet" || line=="@keys") {
            live.externalPose=line.rfind("@perform,",0)==0?std::stoi(line.substr(9)):line=="@external"?172:-1;
            if(line=="@keys") {ui.volume=2;ui.prismView={};tank.state.lamp=0;net.city=0;}
            std::cout<<"ok"<<std::endl;
        } else std::cout<<play::dispatch(tank,line,&live)<<std::endl;
    }
}
