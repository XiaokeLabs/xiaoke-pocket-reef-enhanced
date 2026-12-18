// SPDX-License-Identifier: MIT
// Seeded tests of aquarium actions, simulation and saved-state invariants.
#include "play.hpp"
#include "cJSON.h"
#include <cassert>
#include <iostream>
#include <random>
#include <string>
#include <vector>

using namespace band;

namespace {
void verify(bool condition, std::string_view detail) {
    if (!condition) {
        std::cerr << detail << '\n';
        std::abort();
    }
}

void runFor(Tank& t, int seconds, const Climate& c={}) {
    for (int step=0;step<seconds*4;++step) t.advance(.25f,c);
}

struct Trial {
    Tank tank;
    NetworkView net;
    UI ui;
    Climate climate;
    SoundLog sound;
    Live live{ui,net,climate,sound,0,-1,[](int){return true;}};

    std::string_view apply(const std::string& command) {
        return play::apply(tank,command,&live);
    }
    void expect(const std::string& command, std::string_view expected) {
        const auto result=apply(command);
        verify(result==expected, command+" expected "+std::string(expected)+" got "+std::string(result));
    }
};

void manualCare() {
    struct Service {
        Action action;
        uint8_t Habitat::* metric;
        uint8_t start;
        uint8_t finish;
    };
    for (auto service : {Service{Action::Air,&Habitat::oxygen,44,100},
                         {Action::Filter,&Habitat::dissolved,39,15},
                         {Action::Rinse,&Habitat::clog,88,0},
                         {Action::Refill,&Habitat::level,62,94}}) {
        Trial t;
        t.tank.setAuto(false);
        t.tank.care.*service.metric=service.start;
        const auto command="service,"+std::to_string(int(service.action));
        t.expect(command,"ok");
        t.expect(command,"wait");
        assert(t.tank.cue==service.action);
        runFor(t.tank,8);
        verify(t.tank.care.*service.metric==service.finish,command+" completion");
        assert(t.tank.care.log[0].action==service.action);
        assert(t.tank.care.log[0].before==service.start && t.tank.care.log[0].after==service.finish);
    }
    for(int starting:{215,285}) {
        Trial t;
        t.tank.setAuto(false);
        t.tank.care.water10=starting;
        const auto action=starting<250?Action::Heat:Action::Cool;
        t.expect("service,"+std::to_string(int(action)),"ok");
        runFor(t.tank,8);
        assert(t.tank.care.water10==250 && t.tank.care.log[0].action==action);
        t.expect("service,"+std::to_string(int(action)),"clear");
    }
    Trial water;
    water.tank.setAuto(false);
    water.tank.care.level=88;water.tank.care.dissolved=74;
    water.expect("service,10","ok");
    runFor(water.tank,3);
    assert(water.tank.care.level==73 && water.tank.care.dissolved==74);
    runFor(water.tank,1);
    assert(water.tank.cue==Action::Refill && water.tank.care.level==77 && water.tank.care.dissolved==37);
    runFor(water.tank,4);
    assert(water.tank.care.level==93 && water.tank.care.log[0].action==Action::Exchange);

    Trial knocks;
    knocks.expect("knock,153","ok");assert(knocks.tank.tapped && knocks.tank.startled>0);
    knocks.expect("knock,153","wait");
    runFor(knocks.tank,2);
    knocks.expect("knock,153","ok");
    knocks.tank.care.rest=30;knocks.expect("knock,153","wait");
    for(int toy=0;toy<3;++toy) {
        knocks.expect("toy,"+std::to_string(toy),"ok");
        assert(knocks.tank.state.toy==toy && knocks.tank.toyEnabled());
        knocks.expect("toys,0","ok");knocks.expect("toys,0","ok");
        knocks.expect("toys,2","invalid");knocks.expect("toy,1","changed");
        knocks.tank.changeToy();
        assert(!knocks.tank.toyEnabled() && knocks.tank.state.toy==toy && !knocks.tank.toySpeed);
        knocks.expect("toys,1","ok");knocks.expect("toys,1","ok");
        assert(knocks.tank.toyEnabled() && knocks.tank.state.toy==toy);
    }
}

void timedCare() {
    Climate dark;dark.sensors.lux=0;
    auto automatic=[](Action expected, auto prepare, const Climate& climate=Climate{}) {
        Tank tank;
        tank.patrol=0;
        prepare(tank);
        tank.inspect(climate);
        verify(tank.job.action==expected,actionName(expected));
    };
    automatic(Action::Nursery,[](Tank& t){t.state.stock[2].fullness=14;t.patrol=200;});
    automatic(Action::Heat,[](Tank& t){t.care.water10=169;t.patrol=200;});
    automatic(Action::Cool,[](Tank& t){t.care.water10=321;t.patrol=200;});
    automatic(Action::Air,[](Tank& t){t.care.oxygen=27;t.care.water10=169;t.patrol=200;});
    automatic(Action::Light,[](Tank&){},dark);
    automatic(Action::Refill,[](Tank& t){t.care.level=89;});
    automatic(Action::Exchange,[](Tank& t){t.care.dissolved=64;});
    automatic(Action::Rinse,[](Tank& t){t.care.clog=70;});
    automatic(Action::Vacuum,[](Tank& t){t.addDirt(205,78);t.patrol=200;});
    automatic(Action::Filter,[](Tank& t){t.care.dissolved=35;});
    automatic(Action::Settle,[](Tank& t){t.care.fish[0].stress=60;});
    automatic(Action::Leaves,[](Tank& t){t.deposits.shed(t.care,40);t.deposits.shed(t.care,41);});
    automatic(Action::Wipe,[](Tank& t){t.care.bed[0].film=48;t.restorePositions();});
    automatic(Action::Trim,[](Tank& t){t.care.bed[0].plant=85;});
    automatic(Action::Rescue,[](Tank& t){t.state.stock={};t.patrol=200;});
    Tank tank;
    tank.inspect(dark);assert(tank.job.action==Action::Idle);
    tank.patrol=0;tank.inspect({});assert(tank.patrol==240);
    tank.setAuto(false);tank.care.oxygen=2;tank.inspect(dark);assert(tank.job.action==Action::Idle);
    tank.care.water10=80;tank.state.stock[0].health=1;tank.state.seconds=59;
    tank.second(dark);assert(tank.state.stock[0].life==Life::Empty);
    tank=Tank{};tank.setAuto(false);tank.state.stock[7].life=Life::Egg;
    tank.state.stock[7].eggSeconds=74;
    tank.second(dark);assert(tank.state.stock[7].eggSeconds==74);
    tank.second({});assert(tank.state.stock[7].life==Life::Fish);
}

using Random=std::mt19937;
unsigned choose(Random& rng,unsigned count) {return rng()%count;}
std::string number(Random& rng,std::string_view op,unsigned limit) {
    return std::string(op)+","+std::to_string(choose(rng,limit));
}
std::string position(Random& rng) {
    char command[13];
    std::snprintf(command,sizeof(command),"move,%u%03u%03u",choose(rng,6),24+choose(rng,193),162+choose(rng,41));
    return command;
}
std::string prism(PrismView old, Random& rng) {
    const int inset=choose(rng,PrismView::maxInset+1);
    char command[21];
    std::snprintf(command,sizeof(command),"prism,%u%02u%02u%02u%u%02u%02u%02u",
                  unsigned(old.mode),unsigned(old.inset),unsigned(20+old.dx),unsigned(20+old.dy),
                  choose(rng,3),unsigned(inset),20-inset+choose(rng,2*inset+1),20-inset+choose(rng,2*inset+1));
    return command;
}
std::string sketch(Random& rng) {
    constexpr char digits[]="0123456789abcdef";
    std::string command="draw,";
    for(unsigned n=1+choose(rng,24);n;--n) {
        const auto letter=65+choose(rng,26);
        command+=digits[letter>>4];command+=digits[letter&15];
    }
    command+=',';
    for(unsigned i=0,n=2+choose(rng,95);i<n;++i) {
        for(auto value:{choose(rng,256),choose(rng,256),choose(rng,8)+(i==0?128:0)}) {
            command+=digits[value>>4];command+=digits[value&15];
        }
    }
    return command;
}
void step(Trial& trial, Random& rng, int index) {
    auto& tank=trial.tank;
    auto& cc=trial.climate;
    if(index%23==0) {
        cc.weather={Sky(choose(rng,7)),int(choose(rng,701))-220,choose(rng,2)!=0,
                    {float(choose(rng,25)),float(choose(rng,35)),int(choose(rng,360))}};
        cc.sensors={int(choose(rng,701))-100,choose(rng,2)?-10000:cc.weather.temperature10,
                    int(choose(rng,102))-1,int(choose(rng,201))-100};
        trial.live.externalPose=choose(rng,2)?-1:int(choose(rng,512));
        trial.ui.page=choose(rng,4)?Page::Tank:Page::Prism;
        trial.net.custom=choose(rng,2);
    }
    if(index%13==0) {
        tank.addDirt(choose(rng,240),1+choose(rng,7));
        tank.deposits.shed(tank.care,choose(rng,240));
    }
    const auto action=Action(choose(rng,int(Action::Total)));
    const unsigned zone=choose(rng,3);
    const std::array<std::string,34> commands{
        number(rng,"feed",241),number(rng,"knock",241),number(rng,"toy",4),number(rng,"toys",3),
        number(rng,"auto",3),number(rng,"volume",7),number(rng,"sound",3),
        number(rng,"lamp",4),number(rng,"city",10),number(rng,"garden",200),
        "reset,0",number(rng,"theme",5),number(rng,"spot",37),
        "sweep,"+std::to_string(int(action)),number(rng,"refuge",9),
        number(rng,"return",5),number(rng,"welcome",100),number(rng,"decor",4),number(rng,"song",4),
        "shell,"+std::to_string(choose(rng,3)?tank.care.shell:choose(rng,3)),
        number(rng,"visit",5),number(rng,"erase",5),number(rng,"wipe",4),
        number(rng,"trim",4),number(rng,"leaves",4),number(rng,"vacuum",4),
        "service,"+std::to_string(int(action)),position(rng),prism(trial.ui.prismView,rng),
        sketch(rng),"feed,0","feed,239","spot,"+std::to_string(zone*12+choose(rng,12)),
        "sweep,"+std::to_string(int(Action::Vacuum))
    };
    const auto& command=commands[choose(rng,commands.size())];
    const auto result=trial.apply(command);
    constexpr std::array<std::string_view,10> outcomes{"ok","invalid","wait","locked","clear","occupied","miss","stored","full","changed"};
    verify(std::find(outcomes.begin(),outcomes.end(),result)!=outcomes.end(),command);
    verify(tank.sane(cityCount+1,tank.album),command);
    cc.lamp=tank.state.lamp;
    const unsigned steps=1+choose(rng,33);
    for(unsigned count=0;count<steps;++count) {
        const unsigned elapsed=15+choose(rng,236);
        tank.advance(elapsed/1000.f,cc);
        trial.live.now+=elapsed;
        trial.sound.add(trial.live.now,soundFor(tank.cue));
        tank.cue=Action::Idle;
        verify(tank.sane(cityCount+1,tank.album),command+" during advance "+std::to_string(count));
        assert(tank.pass.length<=12 && tank.waitingCount<=3);
        for(auto position:tank.motion) assert(std::isfinite(position.x) && std::isfinite(position.y));
    }
    if(index%11==0) {
        char output[play::replyLimit];
        verify(play::describe(tank,output,sizeof(output),&trial.live),command+" state exceeds response buffer");
        auto* json=cJSON_Parse(output);
        assert(json && cJSON_GetArraySize(cJSON_GetObjectItem(json,"fish"))==8);
        auto* device=cJSON_GetObjectItem(json,"device");
        assert(cJSON_IsString(cJSON_GetObjectItem(device,"scene")));
        assert(cJSON_GetArraySize(cJSON_GetObjectItem(device,"cues"))<=8);
        cJSON_Delete(json);
    }
    if(index%151==150) {
        // A restart loads persisted state only. Queued actions and motion
        // reinitialize, while the artwork, aquarium and deposits survive.
        Tank restored;
        restored.album=tank.album;
        static_cast<Snapshot&>(restored)=tank;
        verify(restored.sane(cityCount+1,restored.album),command+" after restoring");
        tank=restored;
    }
}

void runSequences() {
    for(unsigned seed:{5,17,31,43,67,89,103,257,701,1229,1999,8191,12011,314159,65537,262147}) {
        Random rng(seed);
        Trial trial;
        for(int index=0;index<2000;++index) {
            // Keep failures reproducible without logging names or settings.
            if(index%250==0) std::cerr<<"seed="<<seed<<" index="<<index<<'\n';
            step(trial,rng,index);
        }
    }
    std::cout<<"PASS sequences 16 seeds x 2000 operations\n";
}
}

int main() {
    manualCare();
    std::cout<<"PASS manual-care\n";
    timedCare();
    std::cout<<"PASS auto-boundaries\n";
    runSequences();
}
