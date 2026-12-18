// SPDX-License-Identifier: MIT
// Validate manual and unattended care as independent workflows.
#include "play.hpp"
#include <cassert>
#include <functional>
#include <iostream>
#include <string>

using namespace band;

namespace {
struct Session {
    Tank tank;
    Climate climate;
    NetworkView network;
    UI ui;
    SoundLog audio;
    Live live{ui,network,climate,audio,0,-1,nullptr};
    uint32_t effects=0;
    bool equipment=false;

    void action(std::string_view command,std::string_view expected="ok") {
        const std::string_view result=play::apply(tank,command,&live);
        if(result!=expected) {
            std::cerr<<command<<" expected "<<expected<<" got "<<result<<'\n';
            std::abort();
        }
    }
    void tick() {
        climate.lamp=tank.state.lamp;
        tank.advance(.1f,climate);
        live.now+=100;
        if(tank.cue!=Action::Idle) {
            audio.add(live.now,soundFor(tank.cue));
            effects|=1u<<int(tank.cue);
            tank.cue=Action::Idle;
        }
        assert(tank.sane(cityCount+1,tank.album));
    }
    void run(int seconds) {for(int i=0;i<seconds*10;++i)tick();}
    const Event& record() const {
        const auto& c=tank.care;
        return c.log[(c.cursor+c.log.size()-1)%c.log.size()];
    }
    void recordScene() {
        const auto expected=tank.job.action;
        if(expected==Action::Idle)return;
        char json[play::replyLimit];
        assert(play::describe(tank,json,sizeof(json),&live));
        assert(std::string_view(json).find(actionName(expected))!=std::string_view::npos);
        if(CleaningPass::handles(expected)) {
            assert(tank.pass.length>0);
            equipment=true;
        } else {
            const auto art=std::string_view(json).find("\"scene\":\"");
            assert(art!=std::string_view::npos);
            equipment|=json[art+9]!='"';
        }
    }
    void finish(Action expected) {
        for(int step=0;step<220;++step) {
            tick();
            if(step%7==0 && tank.job.action==expected)recordScene();
            if(record().action==expected) {
                assert(effects&(1u<<int(expected)));
                return;
            }
        }
        std::cerr<<"Care did not finish: "<<actionName(expected)<<'\n';
        std::abort();
    }
};

void passed(const char* id) {std::cout<<"PASS "<<id<<std::endl;}
void algae(Tank& tank,int zone,int size) {
    tank.care.bed[zone].film=size;
    tank.restorePositions();
}
void leaves(Tank& tank,int x,int count) {
    for(int i=0;i<count;++i)tank.deposits.shed(tank.care,x);
}

void manualMeals() {
    Session game;
    game.action("auto,0");
    game.run(2);
    assert(game.tank.count(Life::Fish)==6 && !game.tank.care.automatic);
    game.tank.state.stock[0].fullness=39;
    game.action("feed,151");
    assert(game.tank.job.action==Action::Feed && game.tank.job.zone==0);
    assert(game.tank.state.stock[0].fullness==39 && game.tank.food[0].x==151);
    game.action("feed,151","wait");
    game.finish(Action::Feed);
    assert(game.tank.state.stock[0].fullness>39 && game.tank.eco.meals>0);
    game.action("feed,151","wait");
    passed("manual-feed-adult");

    game.run(73);
    game.tank.state.stock[2].fullness=13;
    game.action("feed,55");
    assert(game.tank.job.action==Action::Nursery && game.tank.job.zone==2);
    game.finish(Action::Nursery);
    assert(game.tank.state.stock[2].fullness>13);
    passed("manual-feed-fry");

    Session raw;
    raw.action("auto,0");raw.tank.state.stock[0].digestion=1;
    raw.run(1);
    assert(raw.tank.droppings[0].active && raw.tank.state.waste==0);
    raw.action("sweep,9","clear");
    raw.run(22);
    assert(raw.tank.state.waste>=5);
    raw.action("sweep,9");raw.finish(Action::Vacuum);
    assert(raw.tank.state.waste==0);
    passed("manual-waste");

    Session growth;
    growth.action("auto,0");growth.action("lamp,2");
    growth.tank.state.stock[0].growth=growth.tank.state.stock[1].growth=80;
    const auto old=growth.tank.state.stock[2].growth;
    growth.run(90);
    assert(growth.tank.state.stock[2].growth==old && growth.tank.count(Life::Egg)==0);
    growth.action("lamp,1");growth.run(2);
    assert(growth.tank.count(Life::Egg)==1 && growth.tank.eco.genes[6].mother==1);
    assert(growth.tank.state.breedingWait>1700);
    const auto age=growth.tank.state.stock[6].eggSeconds;
    growth.action("lamp,2");growth.run(80);
    assert(growth.tank.state.stock[6].eggSeconds==age);
    growth.action("lamp,1");growth.run(77);
    assert(growth.tank.count(Life::Fish)==7 && growth.tank.eco.hatched==1);
    assert(growth.tank.state.stock[2].growth>old && !growth.tank.lamp && growth.tank.illuminated);
    passed("manual-light");
    passed("manual-growth");
    passed("manual-hatch");

    Session health;
    health.action("auto,0");
    health.tank.care.water10=80;health.tank.state.seconds=59;
    health.tank.state.stock[0].health=2;
    health.tank.state.stock[1].health=1;
    health.run(2);
    assert(health.tank.state.stock[0].health==1 && health.tank.state.stock[1].life==Life::Empty);
    assert(health.tank.job.action==Action::Idle);
    for(int i=0;i<2;++i) {
        health.action("service,4");health.run(9);
        assert(health.record().action==Action::Heat);
    }
    assert(health.tank.care.water10>=150);
    health.run(41);
    assert(health.tank.state.stock[0].health>1);
    passed("manual-health");

    Session empty;
    empty.action("auto,0");empty.tank.state.stock={};
    empty.run(5);assert(empty.tank.count(Life::Fish)==0);
    empty.action("feed,120");empty.finish(Action::Rescue);
    assert(empty.tank.count(Life::Fish)==2 && !empty.tank.care.automatic);
    passed("manual-restart");

    Session refuge;
    refuge.action("auto,0");
    const auto id=refuge.tank.eco.genes[0].id;
    refuge.action("refuge,0");refuge.action("refuge,1");
    refuge.action("refuge,2");refuge.action("refuge,3");
    refuge.action("refuge,4","wait");
    assert(refuge.tank.count(Life::Fish)==2 && refuge.tank.refuge[0].gene.id==id);
    refuge.action("return,0");refuge.action("return,1");refuge.action("return,2");refuge.action("return,3");
    assert(refuge.tank.count(Life::Fish)==6 && refuge.tank.eco.genes[0].id==id);
    passed("manual-refuge");
}

void manualWater() {
    const auto runService=[](const char* id,Action action,auto prepare,auto check) {
        Session game;
        game.action("auto,0");
        prepare(game.tank);
        game.run(1);
        assert(game.tank.job.action==Action::Idle);
        const auto command="service,"+std::to_string(int(action));
        game.action(command);game.action(command,"wait");
        game.finish(action);
        assert(game.equipment && game.tank.job.action==Action::Idle && !game.tank.care.automatic);
        assert(game.record().before!=game.record().after);
        check(game);
        passed(id);
    };
    runService("manual-heat",Action::Heat,[](Tank& t){t.care.water10=218;},
               [](Session& s){assert(s.tank.care.water10==250);s.action("service,4","clear");});
    runService("manual-cool",Action::Cool,[](Tank& t){t.care.water10=286;},
               [](Session& s){assert(s.tank.care.water10==250);s.action("service,5","clear");});
    runService("manual-air",Action::Air,[](Tank& t){t.care.oxygen=44;},
               [](Session& s){assert(s.tank.care.oxygen==100);s.action("service,6","clear");});
    runService("manual-filter",Action::Filter,[](Tank& t){t.care.dissolved=65;},
               [](Session& s){assert(s.tank.care.dissolved==41);});
    runService("manual-rinse",Action::Rinse,[](Tank& t){t.care.clog=83;},
               [](Session& s){assert(!s.tank.care.clog && s.tank.eco.biofilm==52);s.action("service,8","clear");});
    runService("manual-refill",Action::Refill,[](Tank& t){t.care.level=80;},
               [](Session& s){assert(s.tank.care.level==100);s.action("service,11","clear");});
    runService("manual-exchange",Action::Exchange,[](Tank& t){t.care.dissolved=72;t.care.level=79;},
               [](Session& s){assert(s.tank.care.dissolved==36 && s.tank.care.level==84 &&
                                   (s.effects&(1u<<int(Action::Refill))));});
}

void manualCleaning() {
    Session game;
    game.action("auto,0");
    for(auto cmd:{"spot,0","wipe,0","sweep,12","vacuum,0","sweep,9","leaves,0","sweep,14"})
        game.action(cmd,"clear");
    assert(!game.tank.care.cursor && game.tank.job.action==Action::Idle);
    passed("manual-clean-empty");
    algae(game.tank,0,48);algae(game.tank,2,40);
    int tile=0;
    while(!game.tank.deposits.glass[tile])++tile;
    const int before=game.tank.care.bed[0].film;
    const int dots=Deposits::count(game.tank.deposits.glass[tile]);
    game.action("spot,"+std::to_string(tile));game.finish(Action::Wipe);
    assert(!game.tank.deposits.glass[tile] && game.tank.care.bed[0].film==before-dots &&
           game.tank.care.bed[2].film==40);
    passed("manual-spot");
    game.action("wipe,0");game.run(9);
    assert(!game.tank.care.bed[0].film && game.tank.care.bed[2].film==40);
    passed("manual-wipe-zone");
    algae(game.tank,0,38);
    game.action("sweep,12");game.run(18);
    assert(!game.tank.care.bed[0].film && !game.tank.care.bed[2].film);
    passed("manual-wipe-all");

    Session floor;
    floor.action("auto,0");
    floor.tank.addDirt(27,6);floor.tank.addDirt(199,11);
    floor.action("vacuum,0");floor.finish(Action::Vacuum);
    assert(!floor.tank.deposits.bottom[27] && floor.tank.deposits.bottom[199]==11);
    passed("manual-vacuum-zone");
    floor.tank.addDirt(36,5);
    floor.action("sweep,9");floor.run(18);
    assert(!floor.tank.state.waste);
    assert(floor.record().zone==2);
    passed("manual-vacuum-all");

    floor.tank.eco.places[2]={36,197};
    const int growth=floor.tank.care.bed[2].plant;
    floor.action("trim,2");floor.action("move,2230199","invalid");
    floor.action("move,2100199","wait");
    floor.run(4);assert(floor.tank.care.bed[2].plant==growth);
    floor.finish(Action::Trim);
    assert(floor.tank.care.bed[2].plant==48 && floor.tank.care.bed[0].leaves==2 &&
           !floor.tank.care.bed[2].leaves);
    passed("manual-trim");
    leaves(floor.tank,186,2);
    floor.action("leaves,0");floor.finish(Action::Leaves);
    assert(!floor.tank.care.bed[0].leaves && floor.tank.care.bed[2].leaves==2);
    passed("manual-net-zone");
    leaves(floor.tank,27,2);
    floor.action("sweep,14");floor.run(18);
    assert(!floor.tank.care.bed[0].leaves && !floor.tank.care.bed[2].leaves && floor.record().zone==2);
    passed("manual-net-all");
}

void manualDay() {
    Session attended;
    attended.action("auto,0");
    Tank unattended;
    unattended.setAuto(false);

    auto wait=[](Tank& tank,int deadline,const Climate& climate) {
        while(tank.state.seconds<unsigned(deadline)) {
            tank.advance(.25f,climate);
            if(tank.nextSecond<.25f && tank.state.seconds%60==0)
                assert(tank.sane(cityCount+1,tank.album) && !tank.care.automatic);
        }
    };
    unsigned supplied=0,cleaned=0,waterCare=0;
    for(int hour=0;hour<24;++hour) {
        auto& tank=attended.tank;
        auto& care=tank.care;
        const auto letFinish=[&](const std::string& command,int seconds) {
            attended.action(command);
            wait(tank,int(tank.state.seconds)+seconds,attended.climate);
            assert(tank.job.action==Action::Idle);
        };
        if(care.oxygen<70) {letFinish("service,6",10);++waterCare;}
        if(care.water10<220) {letFinish("service,4",10);++waterCare;}
        if(care.water10>280) {letFinish("service,5",10);++waterCare;}
        if(care.level<96) {letFinish("service,11",10);++waterCare;}
        if(care.clog>=45) {letFinish("service,8",10);++waterCare;}
        if(care.dissolved>45) {letFinish("service,10",10);++waterCare;}
        if(tank.state.waste>=10) {letFinish("sweep,9",27);++cleaned;}
        for(int zone=0;zone<3;++zone) if(care.bed[zone].plant>=80)
            letFinish("trim,"+std::to_string(zone),10);
        for(int portion=0;portion<3;++portion) {
            if(tank.hungriest()<0)break;
            letFinish("feed,120",91);
            ++supplied;
        }
        wait(tank,(hour+1)*3600,attended.climate);
        wait(unattended,(hour+1)*3600,{});
        assert(tank.count(Life::Fish)>=6);
    }
    assert(supplied>=10 && cleaned>0 && waterCare>0);
    assert(attended.tank.count(Life::Fish)==8 && attended.tank.eco.hatched==2);
    assert(attended.tank.eco.trimmed>0 && attended.tank.eco.divisions>0);
    for(const auto& f:attended.tank.state.stock)assert(f.life==Life::Fish && f.health>=90);
    assert(unattended.count(Life::Fish)==0 && unattended.count(Life::Egg)==0 &&
           unattended.job.action==Action::Idle && !unattended.care.cursor);
    passed("manual-day");
    std::cout<<"MANUAL DAY visits=24 fish="<<attended.tank.count(Life::Fish)
             <<" feeding="<<supplied<<" cleaning="<<cleaned<<" water-care="<<waterCare
             <<" unattended-fish="<<unattended.count(Life::Fish)<<'\n';
}

void automaticCare() {
    // Advance the real game clock into the inspection and then through each
    // complete action. The fixture sets only starting conditions.
    const auto runCase=[](const char* id,Action action,auto prepare,auto check) {
        Session game;
        game.tank.patrol=1;
        prepare(game);
        game.run(1);
        assert(game.tank.care.automatic && game.tank.job.action==action);
        game.finish(action);
        check(game);
        passed(id);
    };
    runCase("auto-feed-adult",Action::Feed,[](Session& s){s.tank.state.stock[0].fullness=14;},
            [](Session& s){assert(s.tank.state.stock[0].fullness>14 && s.tank.care.mealWait>0);});
    runCase("auto-feed-fry",Action::Nursery,[](Session& s){s.tank.state.stock[2].fullness=35;},
            [](Session& s){assert(s.tank.state.stock[2].fullness>35);});
    runCase("auto-air",Action::Air,[](Session& s){s.tank.care.oxygen=27;s.tank.patrol=200;},
            [](Session& s){assert(s.tank.care.oxygen==83 && s.equipment);});
    runCase("auto-heat",Action::Heat,[](Session& s){s.tank.care.water10=217;},
            [](Session& s){assert(s.tank.care.water10==250 && s.equipment);});
    runCase("auto-cool",Action::Cool,[](Session& s){s.tank.care.water10=286;},
            [](Session& s){assert(s.tank.care.water10==250 && s.equipment);});
    runCase("auto-light",Action::Light,[](Session& s){s.climate.sensors.lux=0;},
            [](Session& s){
                assert(s.tank.lamp && s.tank.illuminated);
                s.climate.weather={Sky::Clear,220,false};s.run(2);
                assert(!s.tank.lamp);
            });
    runCase("auto-refill",Action::Refill,[](Session& s){s.tank.care.level=89;},
            [](Session& s){assert(s.tank.care.level==100 && s.equipment);});
    runCase("auto-exchange",Action::Exchange,[](Session& s){s.tank.care.dissolved=68;},
            [](Session& s){assert(s.tank.care.dissolved==34 && s.equipment && (s.effects&(1u<<int(Action::Refill))));});
    runCase("auto-filter",Action::Filter,[](Session& s){s.tank.care.dissolved=38;},
            [](Session& s){assert(s.tank.care.dissolved==14 && s.equipment);});
    runCase("auto-rinse",Action::Rinse,[](Session& s){s.tank.care.clog=73;},
            [](Session& s){assert(!s.tank.care.clog && s.tank.eco.biofilm==52 && s.equipment);});
    runCase("auto-vacuum",Action::Vacuum,[](Session& s){s.tank.addDirt(145,79);s.tank.patrol=200;},
            [](Session& s){assert(!s.tank.state.waste && s.record().zone==1 && s.equipment);});
    runCase("auto-wipe",Action::Wipe,[](Session& s){algae(s.tank,0,50);},
            [](Session& s){assert(!s.tank.care.bed[0].film && s.equipment);});
    runCase("auto-trim",Action::Trim,[](Session& s){s.tank.care.bed[2].plant=85;},
            [](Session& s){assert(s.tank.care.bed[2].plant==48 && s.tank.care.bed[2].leaves==2 && s.equipment);});
    runCase("auto-net",Action::Leaves,[](Session& s){leaves(s.tank,188,2);},
            [](Session& s){assert(!s.tank.care.bed[2].leaves && s.equipment);});
    runCase("auto-rest",Action::Settle,[](Session& s){s.tank.care.fish[0].stress=78;},
            [](Session& s){assert(s.tank.care.rest>0 && s.tank.care.fish[0].stress<78 && s.equipment);});
    runCase("auto-rescue",Action::Rescue,[](Session& s){s.tank.state.stock={};s.tank.patrol=200;},
            [](Session& s){assert(s.tank.count(Life::Fish)==2 && s.equipment);});

    Session cadence;
    cadence.tank.patrol=0;cadence.run(1);
    assert(cadence.tank.patrol==240);
    cadence.tank.care.dissolved=40;
    cadence.run(239);
    assert(cadence.tank.job.action==Action::Idle && !cadence.tank.care.cursor);
    cadence.run(2);assert(cadence.tank.job.action==Action::Filter);
    passed("auto-cadence");

    Session urgent;
    urgent.tank.care.water10=162;urgent.tank.care.oxygen=21;
    urgent.tank.patrol=230;urgent.run(1);
    assert(urgent.tank.job.action==Action::Air);
    urgent.finish(Action::Air);
    assert(urgent.tank.job.action==Action::Heat && urgent.tank.patrol>200);
    passed("auto-priority");

    Session mode;
    mode.climate.sensors.lux=0;
    mode.action("auto,0");mode.tank.care.oxygen=18;mode.run(5);
    assert(mode.tank.job.action==Action::Idle && !mode.tank.lamp);
    mode.action("auto,1");mode.run(2);assert(mode.tank.job.action==Action::Air);
    mode.action("auto,0");mode.finish(Action::Air);
    mode.run(5);assert(mode.tank.job.action==Action::Idle && !mode.tank.lamp);
    passed("auto-toggle");

    Session beforeRestart;
    beforeRestart.tank.care.oxygen=10;
    beforeRestart.run(2);
    assert(beforeRestart.tank.job.action==Action::Air && beforeRestart.tank.care.oxygen<28);
    Session restarted;
    static_cast<Snapshot&>(restarted.tank)=beforeRestart.tank;
    restarted.tank.album=beforeRestart.tank.album;
    assert(restarted.tank.job.action==Action::Idle && restarted.tank.care.automatic);
    restarted.run(2);
    assert(restarted.tank.job.action==Action::Air);
    restarted.finish(Action::Air);
    assert(restarted.tank.care.oxygen>=70);
    passed("auto-resume");
}
}

int main() {
    manualMeals();
    manualWater();
    manualCleaning();
    automaticCare();
    manualDay();
}
