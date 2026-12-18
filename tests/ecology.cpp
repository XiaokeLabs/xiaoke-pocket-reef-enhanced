// SPDX-License-Identifier: MIT
// Test the firmware's authoritative commands and rendering, including strip mode.
#include "play.hpp"
#include "screen.hpp"
#include "cJSON.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <random>
#include <vector>
using namespace band;
static std::string cmd(Tank& t,int op,int i,int x=120,int y=199) {
    return play::apply(t,"eco,"+std::to_string(t.lagoon.garden.revision)+","+std::to_string(op)+","+
                       std::to_string(i)+","+std::to_string(x)+","+std::to_string(y));
}
static void tick(Tank& t,int seconds) {
    for(int i=0;i<seconds*4;++i) t.advance(.25f,{});
}
static Tank chase() {
    Tank t;t.setAuto(false);t.fishGroup(3);
    auto& a=t.state.stock[0];a.growth=100;a.fullness=34;
    t.hunts[0]={1,t.eco.genes[0].id};
    t.motion[0].x=75;t.motion[0].y=118;t.school[1]={97,118,1};
    assert(t.targetValid(0));
    return t;
}
static void preySize() {
    int cases=0;
    for(int kind=0;kind<8;++kind) for(int growth:{65,74,75,100})
    for(float face:{-1.f,1.f}) for(float heading:{-1.f,1.f})
    for(float z:{0.f,.55f,1.f}) for(int age:{11,30,31,50,70,71}) {
        auto t=chase();
        auto& s=t.lagoon.shoal;
        s.age[1]=age;
        while(s.slipsAway(1,t.hunts[0].id))++s.clock;
        t.state.stock[0].growth=growth;
        t.eco.genes[0].shape=kind;
        auto& m=t.motion[0];
        m={118,104,face};m.z=1-z;
        auto& p=t.school[1];p={120,104,heading};p.z=z;
        const auto lip=t.lipAt(0,m);
        const float radius=p.scale(age)*p.extent(face);
        assert(p.scale(11)<p.scale(31) && p.scale(31)<p.scale(71));
        assert(std::abs(p.scale(71)/p.projection()-.72f)<.001f);
        p.y=m.y+lip.dy;
        p.x=m.x+lip.dx+face*(radius+1.5f);
        t.mouthContact(0);assert(!t.hunts[0].intake && !s.caught);
        p.x=m.x+lip.dx+face*radius;
        t.mouthContact(0);assert(t.hunts[0].intake && !s.caught);
        t.mouthContact(Tank::gulpSeconds);
        assert(s.caught==1 && !s.age[1] && t.farewell.active());
        ++cases;
    }
    auto t=chase();
    for(int growth:{0,24,25,49,50,64}) {
        t.state.stock[0].growth=growth;
        assert(!t.canHunt(0));
    }
    std::printf("PASS %d prey sizes, contact angles, depths and hunter growth boundaries\n",cases);
}
static void ventilationAndSuction() {
    // Sample opposite halves of the cycle with body and tail held still.
    std::array<Color,240*240> quiet{},open{},strips{};
    for(int species=0;species<8;++species) for(int tier=0;tier<4;++tier) for(float dir:{-1.f,1.f}) {
        Swimmer m{120,120,dir};auto f=Tank::fry();f.growth=tier*25;
        Gene g{};g.shape=species;
        quiet.fill(0);open.fill(0);strips.fill(0);
        Art a(quiet.data()),b(open.data());
        animal(a,m,f,g,0);animal(b,m,f,g,.73f);
        for(int y=0;y<240;y+=12){
            Art part(strips.data()+240*y,y,12);
            animal(part,m,f,g,.73f);
        }
        assert(strips==open);
        int lips=0,gill=0;
        for(int y=96;y<144;++y) for(int x=90;x<150;++x) if(quiet[y*240+x]!=open[y*240+x]) {
            const float u=(x-120)*dir*54/Snout::width(f.growth,species);
            assert(u>4);
            if(u>18) ++lips;
            if(u<15) ++gill;
        }
        assert(lips>=2 && gill>=2);
    }
    const auto inspiration=Ventilation::sample(.73f,0,0,0),out=Ventilation::sample(1.18f,0,0,0);
    assert(inspiration.jaw>out.jaw && inspiration.vent<out.vent);
    for(unsigned id=0;id<23;++id) {
        for(int j=0;j<=100;++j) {
            const float u=j*.01f;
            const auto v=Ventilation::sample(3.f+u,id,0,u);
            assert(v.jaw>=0 && v.jaw<=1.0001f && v.vent>=0 && v.vent<=1);
            if(j>=29 && j<=44) assert(v.jaw>.99f);
            if(j>=76)assert(v.jaw<.23f);
            if(j>=67 && j<=71) assert(v.swallow>.99f);
            if(j<35) assert(v.swallow==0);
        }
    }
    for(int hz:{10,15,30,60}) for(float dir:{-1.f,1.f}) for(int stage=0;stage<3;++stage) {
        auto t=chase();auto& m=t.motion[0];m={122,118,dir};m.pitch=.21f;
        t.school[1]={122+dir*26,122,dir};
        t.mouthContact(0);assert(t.hunts[0].intake>0);
        const int n=int((.12f+.19f*stage)*hz);
        for(int frame=0;frame<n;++frame)t.advance(1.f/hz,{});
        assert(t.hunts[0].intake>0 && t.lagoon.shoal.fish()==8);
        for(int reason=0;reason<8;++reason) {
            auto a=t;
            switch(reason) {
             case 0:a.care.oxygen=12;break;
             case 1:a.fishGroup(1);break;
             case 2:a.splash();break;
             case 3:a.food[0].active=true;break;
             case 4:a.eco.genes[0].id=312;break;
             case 5:a.state.stock[0].digestion=12;break;
             case 6:a.fishGroup(2);break;
             case 7:assert(play::apply(a,"refuge,0")==std::string_view("ok"));break;
            }
            a.mouthContact(1.f);
            assert(!a.hunts[0].intake && !a.lagoon.shoal.caught && a.lagoon.shoal.fish()==8);
            if(reason!=7) assert(a.state.stock[0].fullness==34);
        }
        const auto id=t.eco.genes[0].id;int frames=n;
        while(t.hunts[0].intake && frames<hz) {t.advance(1.f/hz,{});++frames;}
        assert(frames==int(std::ceil(.999f*Tank::gulpSeconds*hz)));
        assert(!t.hunts[0].intake && t.state.stock[0].fullness==59 && t.lagoon.shoal.caught==1);
        assert(t.diary(id).meals==1 && t.lagoon.shoal.fish()==7);
        assert((m.visualX()-122)*dir>1 && (m.visualX()-122)*dir<10);
    }
    std::puts("PASS 64 breathing poses, 24 bites and 192 interrupted strikes");
}
static void simultaneousHunts() {
    Tank t;t.setAuto(false);t.fishGroup(3);
    auto& s=t.lagoon.shoal;
    // New and existing residents compete for unique targets. Even a
    // distant target can be approached, with no shared cooldown.
    for(int i=0;i<8;++i) {
        if(i>=6) {t.state.stock[i]=Tank::fry();t.eco.genes[i].id=t.nextFishId();}
        auto& a=t.state.stock[i];
        a.growth=100;a.fullness=10;a.health=70;
        t.motion[i]={28,90,1};
        t.school[i]={205.f+i,114,1};
    }
    for(int step=0;step<20000;++step) {
        ++s.clock;t.seekPrey();
        if(std::all_of(t.hunts.begin(),t.hunts.end(),[](const auto& h){return h.active();}))break;
    }
    unsigned claimed=0;
    for(int i=0;i<8;++i) {
        auto& h=t.hunts[i];assert(t.targetValid(i) && !(claimed&(1u<<h.prey)));
        claimed|=1u<<h.prey;
        t.motion[i]={45.f+43*(i%4),88.f+36*(i/4),1};
        const auto lip=t.lipAt(i,t.motion[i]);
        t.school[h.prey]={t.motion[i].x+lip.dx,t.motion[i].y+lip.dy,-1};
    }
    assert(claimed==255);
    t.hunts[0].age=6;t.followPrey(0,.03f);
    assert(t.hunts[0].active());
    t.mouthContact(0);
    for(const auto& h:t.hunts)assert(h.intake>0);
    auto swapped=t;swapped.vacate(2);swapped.mouthContact(Tank::gulpSeconds);
    assert(swapped.lagoon.shoal.caught==7 && swapped.lagoon.shoal.fish()==1 && swapped.state.stock[2].fullness==10);
    auto unsafe=t;unsafe.care.oxygen=8;unsafe.mouthContact(Tank::gulpSeconds);
    assert(unsafe.leadHunter()<0 && !unsafe.lagoon.shoal.caught && !unsafe.farewell.active());
    std::array<Color,240*240> full{},strip{};
    UI ui;
    frame(full.data(),t,{},{},ui,-1);
    for(int y=0;y<240;y+=12) frame(strip.data()+240*y,t,{},{},ui,-1,y,12);
    assert(full==strip);
    t.mouthContact(Tank::gulpSeconds);
    assert(s.caught==8 && !s.fish() && s.eggs()==4 && t.leadHunter()<0);
    assert(t.farewell.pending==7);
    for(int i=0;i<8;++i) {
        assert(t.state.stock[i].fullness==35 && t.farewell.active());
        t.farewell.step(t.farewell.duration);
    }
    assert(!t.farewell.active());
    auto legacy=s;legacy.nursery.wait=45;assert(legacy.valid());
    legacy.nursery.wait=46;assert(!legacy.valid());
    std::puts("PASS eight simultaneous hunters, distinct targets, swaps, exhaustion, shelter, strip rendering and farewell queue");
}
static void foodChain() {
    Tank t;
    assert(!t.lagoon.shoal.enabled && t.count(Life::Fish)==6);
    assert(cmd(t,5,1)=="ok");
    auto& s=t.lagoon.shoal;
    assert(s.fish()==8 && t.count(Life::Fish)==6);
    t.state.stock[6]=Tank::fry();t.state.stock[7].life=Life::Egg;
    assert(!t.canHunt(0) && !t.count(Life::Empty));
    tick(t,90);assert(t.count(Life::Fish)==8 && !s.caught);
    t.fishGroup(0);auto before=s.clock;
    tick(t,90);assert(s.clock==before && !s.mode && !s.caught);
    t.fishGroup(2);assert(s.admitted==8 && s.fish()==8);
    t.state.stock={};t.setAuto(false);assert(t.feedGroup());
    tick(t,15);assert(!t.count(Life::Fish) && !t.crumbs.active && s.energy>65);
    assert(t.feed());assert(t.count(Life::Fish)==2 && s.fish()==8);
    std::puts("PASS A01 A02 A03 B01 independent, pause, full and empty");

    t=chase();t.mouthContact(0);
    assert(t.hunts[0].intake>0 && !s.caught && s.fish()==8 && t.state.stock[0].fullness==34);
    t.advance(.32f,{});assert(!s.caught && t.hunts[0].intake>.4f);
    t.advance(.32f,{});
    assert(s.caught==1 && s.fish()==7 && t.state.stock[0].fullness==59 && t.state.stock[0].digestion==24);
    t.mouthContact(0);assert(s.caught==1);
    tick(t,24);assert(t.droppings[0].active);
    auto id=t.eco.genes[0].id;
    // Old catch timestamps must never act as a lock, even across a pause.
    s.clock=24;s.capture(2,id);s.capture(3,id);
    assert(s.caught==3 && s.fish()==5);
    t.fishGroup(0);t.fishGroup(3);assert(s.caught==3 && s.clock==24);
    t.state.stock[0].fullness=34;assert(t.canHunt(0));
    for(int reason=0;reason<10;reason++) {
        t=chase();
        switch(reason) {
        case 0:t.splash();break;
        case 1:t.care.oxygen=10;break;
        case 2:t.food[0].active=true;break;
        case 3:t.fishGroup(1);break;
        case 4:t.school[1]={87,190,1};break;
        case 5:assert(play::apply(t,"refuge,0")==std::string_view("ok"));break;
        case 6:t.care.fish[0].design=1;break;
        case 7:t.eco.genes[0].id=33;break;
        case 8:t.fishGroup(2);break;
        case 9:t.hunts[0].spent=12;t.moveSchool(.02f);break;
        }
        t.mouthContact(0);assert(!s.caught && s.fish()==8);
    }
    t=chase();s.age[5]=s.age[6]=s.age[7]=0;
    t.mouthContact(0);t.mouthContact(Tank::gulpSeconds);assert(s.fish()==4);
    t.farewell.step(t.farewell.duration);t.hunts[3]={2,t.eco.genes[3].id};
    t.state.stock[3].growth=100;t.state.stock[3].fullness=30;
    t.motion[3]=t.motion[0];t.school[2]={97,118,1};
    t.mouthContact(0);t.mouthContact(Tank::gulpSeconds);assert(s.caught==2 && s.fish()==3);
    t=chase();s.age[1]=1;t.mouthContact(0);assert(!s.caught && !t.hunts[0].intake && s.occupied()==8);
    for(int age:{11,30,31,70}) {
        unsigned escaped=0;
        for(int n=0;n<1000;++n) {
            t=chase();s.clock=180*n;s.age[1]=age;
            t.mouthContact(0);t.mouthContact(Tank::gulpSeconds);
            assert(s.escaped+s.caught==1 && t.farewell.active()==bool(s.caught));
            escaped+=s.escaped;
        }
        assert(std::abs(int(escaped)-(age<31?800:500))<60);
    }
    t=chase();s.mode=1;t.mouthContact(0);assert(!s.caught && s.escaped==1);
    t=chase();t.state.stock[0].fullness=100;t.mouthContact(0);assert(!s.caught && !t.hunts[0].active());
    t=chase();t.state.stock[0].fullness=99;t.mouthContact(0);t.mouthContact(Tank::gulpSeconds);
    assert(s.caught==1 && t.state.stock[0].fullness==100);
    std::puts("PASS A06 B02 B03 B04 B05 B06 B09 contact, appetite, no quota and fry escapes");

    t=chase();s.age={};s.age[1]=Shoal::adult;
    t.mouthContact(0);t.mouthContact(Tank::gulpSeconds);
    assert(!s.fish() && s.eggs()==4 && s.hatchMinutes()==10);
    assert(s.nursery.wait==Shoal::broodMinutes && s.nursery.supplied && !t.placeEggs());
    t.fishGroup(0);tick(t,75);assert(s.hatchMinutes()==10);
    t.fishGroup(3);t.care.oxygen=10;tick(t,125);assert(s.hatchMinutes()==10);
    assert(s.nursery.wait==Shoal::broodMinutes);
    t.care.oxygen=90;t.care.dissolved=0;t.care.water10=250;t.care.level=98;t.clean();
    t.state.stock[0].fullness=100;t.state.lamp=2;
    t.state.seconds=240;tick(t,599);assert(!s.fish() && s.hatchMinutes()==1);
    tick(t,1);assert(s.hatched==4 && s.fish()==4 && !s.eggs() && !s.parents());
    assert(s.nursery.wait==Shoal::broodMinutes-10 && !s.nursery.supplied);
    auto assisted=t;
    assert(assisted.needsParents() && assisted.rescueGroup() && !assisted.rescueGroup());
    assert(assisted.lagoon.shoal.parents()==2 && assisted.lagoon.shoal.fish()==6);
    t.fishGroup(1);t.setAuto(true);tick(t,3600);
    assert(s.parents()>=4 && s.hatched>=4);
    t=Tank{};t.fishGroup(1);
    s.age={};s.age[0]=1;s.age[1]=1;assert(!t.rescueGroup());
    s.age={};t.setAuto(false);t.care.oxygen=10;assert(!t.rescueGroup());
    t.care.oxygen=90;t.care.dissolved=0;t.care.water10=250;t.care.level=98;t.clean();
    assert(t.rescueGroup() && s.fish()==4 && !t.rescueGroup());
    t=Tank{};t.fishGroup(1);t.lagoon.shoal.age={};t.patrol=0;t.inspect({});
    assert(t.lagoon.shoal.fish()==4);
    std::puts("PASS B07 B08 natural recovery and distinct rescue");
    for(int diet=0;diet<3;++diet) {
        t=Tank{};t.setAuto(false);t.state.stock[0].growth=80;
        t.state.stock[0].fullness=10;assert(cmd(t,8,diet)=="ok");
        t.food[0]={t.motion[0].x+t.mouthReach(0),t.motion[0].y,true,0};t.advance(.01f,{});
        assert(t.food[0].active && t.food[0].eater==0 && !t.eco.meals);
        for(int k=0;k<25;++k) t.advance(.01f,{});
        assert(!t.food[0].active && t.state.stock[0].fullness==(diet==0?36:diet==1?32:39));
        assert(t.eco.meals==1);
    }
    std::puts("PASS C01 C02 diet and single serving");
}
static void garden() {
    Tank t;t.setAuto(false);
    auto& g=t.lagoon.garden;
    t.care.bed[0].film=7;t.restorePositions();auto wall=t.deposits.glass;
    assert(cmd(t,1,0,181)=="ok" && t.gardenZone(0)==2);
    assert(t.deposits.glass==wall && cmd(t,1,1,180)=="occupied");
    t.growth(0)=91;
    assert(cmd(t,4,0,38)=="ok");assert(cmd(t,2,0)=="wait");
    tick(t,4);assert(t.growth(0)==91 && !t.planted(3));
    tick(t,1);assert(t.growth(0)==48 && t.planted(3) && t.growth(3)==15);
    tick(t,3);assert(t.care.bed[2].leaves==1 && !t.care.bed[0].leaves && t.care.log[0].zone==2);
    assert(cmd(t,0,4)=="ok");assert(cmd(t,0,0,64)=="occupied");
    assert(cmd(t,9,3,163)=="ok" && t.location(4).x==163);
    assert(cmd(t,1,4,61)=="occupied");
    assert(cmd(t,2,4)=="ok" && !t.planted(4));assert(cmd(t,2,4)=="changed");
    assert(cmd(t,0,11)=="locked");
    assert(cmd(t,10,2)=="ok" && t.location(0).x==59);assert(t.deposits.glass==wall);
    auto version=g.revision;assert(cmd(t,0,3,148)=="ok");
    std::string stale="eco,"+std::to_string(version)+",2,0,120,199";
    assert(std::string_view(play::apply(t,stale))=="changed" && t.planted(0));
    for(auto invalid:{"eco,","eco,0,","eco,-1,0,1,2,3","eco,4294967296,0,0,0,0","eco,1,1,0,32,180,0"})
        assert(std::string_view(play::apply(t,invalid))=="invalid");
    assert(cmd(t,0,1,23)=="invalid" && cmd(t,0,1,217)=="invalid");
    assert(cmd(t,5,4)=="invalid" && cmd(t,8,3)=="invalid");
    std::puts("PASS D01 D02 D03 D04 D06 G02 moved plants, clippings, concurrency");
    t=Tank{};t.state.stock[0].life=Life::Egg;t.growth(0)=89;
    assert(cmd(t,2,0)=="shelter" && !t.start(Action::Trim,0));
    assert(cmd(t,10,1)=="shelter");
    t=Tank{};t.fishGroup(2);t.school[1]={210,165,1};
    assert(cmd(t,2,2)=="shelter" && cmd(t,3,2)=="ok");
    tick(t,8);assert(t.growth(2)==48);
    for(int k=0;k<Garden::species;++k) {
        t=Tank{};t.care.found=3;t.setAuto(false);
        assert(cmd(t,0,k,154)=="ok");
        assert(t.planted(3) && t.species(3)==k);
        t.root(3).shoots=0;t.growth(3)=0;
        t.state.seconds=24*60;t.minuteGarden({});
        assert(t.growth(3)>0 && t.root(3).shoots==1);
        t.growth(3)=80;t.state.seconds=60*60;t.minuteGarden({});
        if(k==9) assert(g.flowers&8);
        if(k==3 || k==8) assert(t.planted(4));
        assert(t.start(Action::Trim,3));tick(t,8);assert(t.growth(3)==48);
        assert(cmd(t,2,3)=="ok");tick(t,60);assert(!t.planted(3));
    }
    t=Tank{};t.care.found=3;assert(cmd(t,0,8,56)=="ok");t.growth(3)=75;
    t.state.seconds=600;t.minuteGarden({});assert(t.root(0).shade==1);
    t.patrol=0;t.inspect({});assert(t.job.action==Action::Trim && t.job.zone==3);
    tick(t,8);assert(t.growth(3)==48);
    std::puts("PASS D05 D07 D08 E01 shelter, regrowth, 12 species, shade");
}
static void relocation() {
    Tank t;t.setAuto(false);
    // Reuse a legacy bed for a rock-mounted plant. Let it shed naturally
    // after moving the rock into a different cleaning area.
    assert(cmd(t,2,0)=="ok" && cmd(t,0,4,48)=="ok" && t.species(0)==4);
    assert(cmd(t,9,3,186)=="ok");
    t.growth(0)=91;
    t.state.seconds=30*60;
    t.minuteGarden({});
    assert(t.deposits.leaves[186/5]==1 && !t.care.bed[0].leaves);
    assert(t.care.bed[2].leaves==1 && t.deposits.glass==Deposits{}.glass);
    t=Tank{};
    auto rev=t.lagoon.garden.revision;
    assert(play::apply(t,"move,0118199")==std::string_view("wait"));
    assert(play::apply(t,"garden,56")==std::string_view("wait"));
    assert(t.lagoon.garden.revision==rev && t.location(0).x==56 && t.location(1).x==118);
    t.state.stock[0].life=Life::Egg;
    assert(play::apply(t,"move,0098199")==std::string_view("wait"));
    std::puts("PASS D01 D04 G02 primary attached leaf and legacy position constraints");
}
static void careLoops() {
    Tank t;t.setAuto(false);t.fishGroup(3);
    auto& s=t.lagoon.shoal;
    t.care.oxygen=4;t.care.clog=100;
    s.age[7]=4;
    tick(t,120);
    assert(t.state.stock[0].health<100 && !t.safeWater() && !s.caught && s.age[7]==4 && !s.hatched);
    const auto low=t.state.stock[0].health;
    t.setAuto(true);
    tick(t,1);assert(t.job.action==Action::Air);
    tick(t,1800);
    assert(t.care.oxygen>=45 && t.care.clog<70 && s.hatched && t.safeWater() && t.state.stock[0].health>low);
    std::printf("PASS low oxygen health=%u recovered=%u\n",low,t.state.stock[0].health);
    t=Tank{};t.fishGroup(1);t.setAuto(false);t.state.stock={};t.state.stock[0].life=Life::Egg;
    assert(!t.feed() && s.fish()==8);
    t.setAuto(true);tick(t,10);assert(t.count(Life::Egg)==1 && !t.count(Life::Fish));
    std::puts("PASS A03 A04 E02 oxygen failure, paused eggs, urgent air, recovery and separate rescue");

    t=Tank{};t.setAuto(false);t.fishGroup(1);
    t.eco.nutrients=50;t.care.bed[0].film=4;t.restorePositions();
    auto bio=t.eco.biofilm;
    t.eco.forage(t.care,0,9);
    assert(t.eco.biofilm==bio && t.care.bed[0].film==3);
    s.energy=90;s.plankton=11;
    t.state.seconds=12*60;t.minuteGarden({});assert(s.plankton==12);
    t.state.seconds=24*60;t.minuteGarden({});assert(s.plankton==12);
    s.energy=28;t.state.seconds=30*60;t.minuteGarden({});assert(s.plankton==11 && s.energy>28);
    assert(t.care.bed[1].dirt==1);
    // Two equivalent leaf deposits. Only the one left in the tank can decay.
    for(bool cleared:{false,true}) {
        t=Tank{};t.setAuto(false);
        t.deposits.shed(t.care,110);
        if(cleared) {
            assert(t.localCare(7));tick(t,25);
            assert(!t.care.bed[1].leaves && !t.localCare(7));
        }
        auto n=t.eco.nutrients;
        t.state.seconds=45*60;t.minuteGarden({});
        assert(!t.care.bed[1].leaves && t.care.bed[1].dirt==(cleared?0:3));
        assert(t.eco.nutrients==n+(cleared?0:2));
    }
    std::puts("PASS C03 C04 E03 plankton, grazers, netted leaves and uncollected decay");
    t=Tank{};t.fishGroup(2);t.setAuto(false);
    for(int i=0;i<3;++i)t.growth(i)=82;
    t.care.oxygen=70;t.care.clog=75;t.state.seconds=15*3600+60;
    t.minuteGarden({});
    assert(t.care.oxygen<70 && !t.root(0).shade);
    Climate dark;dark.lamp=2;t.setAuto(true);t.state.seconds=0;t.patrol=0;
    t.inspect(dark);assert(!t.lamp && t.job.action!=Action::Light);
    t=Tank{};t.setAuto(false);t.care.found=3;
    assert(cmd(t,0,9,70)=="ok");t.growth(3)=70;
    t.state.seconds=3600;t.minuteGarden({});assert(t.lagoon.garden.flowers&8);
    t.state.seconds=7200;t.minuteGarden({});assert(!(t.lagoon.garden.flowers&8) && t.care.bed[0].leaves==1);
    t=Tank{};t.setAuto(false);t.care.water10=250;
    for(int m=10;m<=510;m+=10){t.state.seconds=m*60;t.minuteGarden(dark);}
    assert(t.planted(0) && !t.growth(0));
    t.state.seconds=516*60;t.minuteGarden({});assert(t.growth(0)>0);
    assert(cmd(t,2,0)=="ok");t.state.seconds=522*60;t.minuteGarden({});assert(!t.planted(0));
    std::puts("PASS C05 D07 D08 E01 dark canopy load, light override, flowers, dormant roots and removal");

    // The aquarium must reach a usable state even with no phone or sensors.
    t=Tank{};t.setAuto(false);
    assert(!t.localCare(6) && !t.localCare(7));
    assert(t.localCare(1) && t.localCare(2) && t.localCare(3));
    assert(t.localCare(4) && !t.localCare(4));tick(t,32);
    assert(t.localCare(0) && !t.localCare(5));t.lagoon.shoal.age={};
    assert(t.localCare(1) && t.localCare(5));
    assert(t.localCare(9));t.growth(3)=98;
    assert(t.localCare(8));tick(t,9);assert(t.growth(3)==48);
    t=Tank{};t.setAuto(false);t.care.oxygen=40;t.care.water10=195;t.care.clog=95;t.care.dissolved=85;t.care.level=50;
    for(int row:{10,11,12,13,14,15,16}) {
        if(row==12)t.care.water10=300;
        assert(t.localCare(row));tick(t,10);assert(t.job.action==Action::Idle);
    }
    t=Tank{};t.fishGroup(1);
    for(int i=0;i<3;++i){t.care.bed[i].film=58;t.addDirt(33+80*i,12);t.growth(i)=95;}
    t.restorePositions();t.care.oxygen=16;t.patrol=0;
    tick(t,1);assert(t.job.action==Action::Air);
    // New droppings may land after the initial cleanup. Verify that each
    // seeded column actually empties, and the three zones meet the original
    // bounds together within four hours. Do not attribute fresh waste to the
    // initial incident just because the same zone is dirty again at 04:00.
    unsigned cleared=0;
    int firstClean=0;
    for(int minute=1;minute<=240;++minute) {
        tick(t,60);
        bool clean=true;
        for(int z=0;z<3;++z) {
            if(!t.deposits.bottom[33+80*z]) cleared|=1u<<z;
            clean &= t.care.bed[z].film<48 && t.care.bed[z].dirt<12 && t.growth(z)<90;
        }
        if(clean && cleared==7 && !firstClean) firstClean=minute;
    }
    assert(firstClean && t.eco.trimmed>=3 && t.state.waste<25);
    for(int z=0;z<3;++z) assert(t.care.bed[z].film<48 && t.growth(z)<90);
    std::printf("PASS original deposits cleared and zones serviced by minute %d, waste at four hours %d\n",firstClean,t.state.waste);
    std::puts("PASS E04 E05 device-only controls, urgent priority and eventual service in all zones");
}
static void displays() {
    Tank t;UI ui;NetworkView net;Climate climate;SoundLog log;
    t.fishGroup(3);t.lagoon.shoal.seed(4);t.care.found=3;
    assert(cmd(t,0,9,125)=="ok" && cmd(t,0,11)=="ok");
    t.growth(3)=90;t.growth(4)=73;t.lagoon.garden.flowers|=8;
    for(int j=0;j<8;++j) {t.state.stock[j]=Tank::fry();t.state.stock[j].growth=100;}
    tick(t,4);
    std::vector<uint16_t> full(240*240),strip(full.size());
    int frames=0;
    for(unsigned flags=0;flags<64;++flags) if(!(flags&32) || flags&8) {
        for(bool ready:{false,true}) {
            ui.controls=controlMode(flags,ready);
            for(PrismView view:{PrismView{},PrismView{1,12,3,-2},PrismView{2,20,-20,20},PrismView{1,0,0,0}}) {
                ui.prismView=view;
                ui.page=Page::Tank;frame(full.data(),t,climate,net,ui,-1);
                for(int j=0;j<240;j+=40) frame(strip.data()+j*240,t,climate,net,ui,-1,j,40);
                assert(full==strip);++frames;
                if(flags==7 && ready && view.mode==1 && view.inset==12) {
                    const auto* path=std::getenv("REEF_FRAME_DIR");
                    const std::filesystem::path dir=path?path:"build/eco-qa";
                    std::filesystem::create_directories(dir);
                    auto f=std::fopen((dir/"eco.ppm").c_str(),"wb");assert(f);
                    std::fprintf(f,"P6\n240 240\n255\n");
                    for(int y=239;y>=0;--y)for(int x=0;x<240;++x) {
                        auto c=full[y*240+x];std::fputc((c>>11)*255/31,f);
                        std::fputc(((c>>5)&63)*255/63,f);std::fputc((c&31)*255/31,f);
                    }
                    std::fclose(f);
                }
            }
            ui.page=Page::Habitat;
            for(int i=0;i<habitatCount;i+=pageRows(ui.controls)) {
                ui.row=i;frame(full.data(),t,climate,net,ui,-1);
                if(ui.controls.touch) {
                    ReefControls c;auto b=menuItem(0,ui.controls);
                    auto ev=c.pointer(ui.page,ui.controls,true,b.x+20,b.y+6,i);
                    assert(ev.action==Control::Primary && ev.row==i);
                    assert(c.pointer(ui.page,ui.controls,true,b.x+20,b.y+6,i).action==Control::None);
                }
            }
        }
    }
    std::printf("PASS G03 frames=%d strip/full and input\n",frames);
    for(int i=0;i<8;i++) log.add(1000,Sound::Feed);
    Live live{ui,net,climate,log,1000,256,nullptr};
    std::string points="808080";for(int i=1;i<96;i++)points+="f01007";
    for(int i=0;i<4;++i) assert(play::apply(t,"draw,4142434445464748494a4b4c4d4e4f505152535455565758,"+points)==std::string_view("stored"));
    for(int i=0;i<3;++i)assert(play::apply(t,"handword,53c,"+points)==std::string_view("ok"));
    for(int j=0;j<8;++j) t.care.log[j]={123456789,Action::Trim,2,98,48};
    std::vector<char> buf(play::replyLimit);
    unsigned crowdedPairs=0;
    auto sample=[&](int pose,bool pressure=false) {
        live.externalPose=pose;
        size_t largest=0;
        for(int i=1;i<int(Action::Total);++i) {
            t.job={Action(i),0,4,86};t.jobElapsed=4;
            assert(play::describe(t,buf.data(),buf.size(),&live));
            largest=std::max(largest,std::strlen(buf.data()));
            if(!pressure) continue;
            auto json=cJSON_ParseWithOpts(buf.data(),nullptr,true);
            assert(json);
            auto device=cJSON_GetObjectItemCaseSensitive(json,"device");
            auto current=cJSON_GetObjectItemCaseSensitive(device,"pose");
            auto hunts=cJSON_GetObjectItemCaseSensitive(json,"hunts");
            assert(cJSON_IsNumber(current) && current->valueint==pose);
            assert(cJSON_IsArray(hunts) && cJSON_GetArraySize(hunts)==8);
            for(int k=0;k<8;k++) {
                auto pair=cJSON_GetArrayItem(hunts,k);
                assert(cJSON_GetArraySize(pair)==3);
                assert(cJSON_GetArrayItem(pair,0)->valueint==k && cJSON_GetArrayItem(pair,1)->valueint==k+4);
            }
            cJSON_Delete(json);
            frame(full.data(),t,climate,net,ui,pose);
            for(int top=0;top<240;top+=40) frame(strip.data()+top*240,t,climate,net,ui,pose,top,40);
            assert(full==strip);
            ++crowdedPairs;
        }
        return largest;
    };
    // A real catch during warm-up overrides external music. Finish that
    // cue before sweeping every external pose, then fill the school again.
    while(t.farewell.active()) t.farewell.step(t.farewell.duration);
    t.lagoon.shoal.seed(12);
    const auto largest=sample(256);
    std::printf("STATE peak=%zu capacity=%zu snapshot=%zu tank=%zu\n",largest,play::replyLimit,sizeof(Snapshot),sizeof(Tank));
    assert(largest<play::replyLimit);

    // Exercise long numeric fields and simultaneous effects. This is a
    // serialization stress case, independent of which events can coincide.
    t.state.seconds=315360000;t.shells=3650;t.elapsed=1199;
    t.eco.completedDays=3650;t.eco.meals=539130;t.eco.stableMinutes=5256000;t.eco.spawned=28930;t.eco.hatched=28922;
    t.eco.divisions=100000;t.eco.trimmed=123456;t.eco.concerts=12345;
    for(auto& pet:t.eco.cleaners) pet.meals=703650;
    auto& grp=t.lagoon.shoal;
    grp.caught=534857;grp.escaped=1500000;grp.hatched=grp.caught;t.lagoon.garden.revision=12345678;
    for(int i=0;i<8;i++){
        auto& g=t.eco.genes[i];g.id=60000+i;g.generation=255;g.mother=49998;g.father=49999;
        auto& a=t.motion[i];a.x=195-i*10;a.y=145;a.turn=-1;a.direction=-1;a.pitch=-.25f;
        a.visualVX=-34.5;a.visualVY=-21.3;a.finPhase=5.6f;a.finRate=10.f;
        t.care.fish[i].stress=100;
        t.hunts[i]={int8_t(i+4),g.id};
        t.hunts[i].intake=.4f+.04f*i;
        t.droppings[i]={145.f+i,163,true};
    }
    for(auto& pellet:t.food)pellet={130,163,true};
    for(auto& f:t.school){f.x=195;f.y=158;f.vx=-27;f.vy=-18;f.yaw=-1;f.phase=6.12f;}
    for(auto& a:t.deposits.glass)a=15;
    t.startedJobs=1989564;
    net.custom=true;std::memset(net.customName,'Z',sizeof(net.customName)-1);
    net.customName[sizeof(net.customName)-1]=0;
    climate.sensors={32500,235,212,-88};
    live.now=315360000000ULL;log.sequence=1729500;
    for(auto& event:log.events) event={live.now-1100,Sound::Feed};
    size_t crowded=0;
    ui.controls=controlMode(TouchPanel);
    ui.page=Page::Tank;ui.prismView={PrismView::Reflected,12,3,-2};
    for(int pose=0;pose<512;++pose) crowded=std::max(crowded,sample(pose,true));
    assert(crowdedPairs==512*(int(Action::Total)-1));
    assert(crowded>largest && crowded<play::replyLimit);
    std::printf("STATE crowded=%zu capacity=%zu\n",crowded,play::replyLimit);
    std::printf("PASS full-phase crowded=%u pairs=8 JSON and strip/full\n",crowdedPairs);
    std::puts("PASS H02 full state");
}
static void nursery() {
    Tank t;t.setAuto(false);
    auto& s=t.lagoon.shoal;
    assert(!t.placeEggs() && t.fishGroup(3));
    s.seed(1);
    assert(s.fish()==9 && !t.placeEggs());
    s.capture(8,5);
    t.care.oxygen=20;assert(!t.placeEggs());t.care.oxygen=90;
    const auto version=t.lagoon.garden.revision;
    assert(cmd(t,12,0)=="ok" && !t.placeEggs() && cmd(t,12,0)=="clear");
    assert(t.lagoon.garden.revision==version+1 && s.eggs()==4 && s.nursery.wait==Shoal::broodMinutes);
    assert(cmd(t,9,3,173,170)=="shelter" && cmd(t,10,2)=="shelter");
    assert(play::apply(t,"move,3173170")==std::string_view("wait"));
    for(int i=0;i<8;++i)s.capture(i,5);
    assert(s.eggs()==4 && !s.fish());
    auto minute=[&] {
        t.care.oxygen=96;t.care.water10=248;t.care.level=98;t.care.dissolved=0;t.clean();
        t.state.seconds+=60;t.minuteGarden({});
    };
    for(int i=0;i<10;++i)minute();
    assert(s.fish()==4 && s.hatched==4 && s.nursery.wait==Shoal::broodMinutes-10);
    for(int i=8;i<12;++i)s.capture(i,5);
    assert(t.fishGroup(0) && t.fishGroup(3) && !s.occupied() && s.nursery.wait==Shoal::broodMinutes-10);
    t.setAuto(true);t.patrol=0;t.inspect({});
    assert(!s.occupied() && s.admitted==9);
    t.setAuto(false);
    for(int i=0;i<Shoal::broodMinutes-11;++i)minute();
    assert(!s.occupied() && s.nursery.wait==1);
    minute();assert(s.eggs()==4 && s.nursery.wait==Shoal::broodMinutes);
    for(int i=0;i<10;++i)minute();
    assert(s.fish()==4 && s.hatched==8 && s.admitted+s.hatched==s.caught+4);
    assert(cmd(t,9,3,173,170)=="ok");
    t.moveSchool(.02f);
    for(const auto& m:t.school) if(m.x) assert(t.insideCave(m.x,m.y));
    assert(t.caveBusy() && cmd(t,9,3,116,198)=="shelter");
    t=chase();t.eco.places[3]={97,127};assert(!t.targetValid(0));
    t.mouthContact(0);assert(t.leadHunter()<0 && !s.caught && !t.farewell.active());
    for(int dir:{-1,1}) {
        const Scenery p{120,191};
        Swimmer m{120.f-70*dir,188.f,float(dir)};
        for(int step=0;step<128;++step) {
            m.swim(1.f/32,dir*70.f,188-m.y,51,34,true,1,&p);
            assert(std::abs(m.x-p.x)>=24 || m.y<=p.y-19);
        }
        assert((m.x-p.x)*dir>28);
    }
    std::puts("PASS B10 B11 cave, manual release, no duplication, zero stock and replenishment");
}
static void visits() {
    using Phase=Tank::CaveVisit;
    int arrivals=0,groups=0,sizes=0,delays=0;
    for(int hz:{4,10,15,32,60}) for(auto cave: {Scenery{87,199},Scenery{24,162},Scenery{216,202}}) {
        Tank t;t.setAuto(false);t.fishGroup(1);
        auto& s=t.lagoon.shoal;s.seed(4);
        t.eco.places[3]=cave;
        for(int k=0;k<12;k+=2)s.age[k]=12+k*4;
        const float dt=1.f/hz;
        int started=0,completed=0,previous=0;
        float at=-1;
        for(int n=0;n<900*hz;++n) {
            const auto last=t.visit;
            const auto old=t.school;
            t.elapsed+=dt;t.moveSchool(dt);
            const auto& v=t.visit;
            if(!last.count && v.count) {
                assert(v.count<=3 && s.fish()==12);
                if(!started)assert(t.elapsed>=27 && t.elapsed<=53);
                else {
                    assert(t.elapsed-at>=44 && t.elapsed-at<=106);
                    if(previous!=int(t.elapsed-at))++delays;
                    previous=int(t.elapsed-at);
                }
                ++groups;
                sizes|=1<<v.count;
                for(int k=0;k<v.count;++k)for(int j=0;j<k;++j)assert(v.slots[j]!=v.slots[k]);
                started+=v.count;
            }
            if(v.phase==Phase::Inside) {
                const auto& p=t.school[v.slots[0]];
                assert(t.insideCave(p.x,p.y) && t.caveBusy() && t.sheltered(p.x,p.y));
                assert(p.z>.62f && t.groupStatus()==10);
                if(last.phase!=v.phase) {++arrivals;++completed;}
            }
            if(v.count<last.count) {
                const auto& p=t.school[last.slots[0]];
                assert(last.phase==Phase::Leave && !t.insideCave(p.x,p.y));
                if(!v.count) {at=t.elapsed;assert(started==completed);}
            }
            for(int k=0;k<12;++k) if(old[k].x) {
                const auto& p=t.school[k];
                assert(std::abs(p.x-std::clamp(old[k].x+p.vx*dt,14.f,226.f))<.00002f);
                assert(std::abs(p.y-std::clamp(old[k].y+p.vy*dt,42.f,194.f))<.00002f);
            }
        }
        assert(completed>=6 && !s.caught && !s.hatched && s.energy==65);
    }
    assert(sizes==14 && delays>10);
    std::printf("PASS %d voluntary visits in %d parties, raised and edge caves, 4-60 Hz\n",arrivals,groups);

    // Drive a real party to the threshold, then interrupt it at different stages.
    Tank start;start.setAuto(false);start.fishGroup(1);start.visit.wait=0;
    start.advance(.03125f,{});
    assert(start.visit.count && start.groupStatus()==10);
    auto moved=start;
    assert(cmd(moved,9,3,196,175)=="ok");
    moved.advance(.03f,{});assert(!moved.visit.count);
    auto inside=start;
    for(int i=0;i<640 && inside.visit.phase!=Phase::Inside;++i) inside.advance(.03125f,{});
    assert(inside.visit.phase==Phase::Inside);
    assert(cmd(inside,9,3,196,175)=="shelter" && cmd(inside,10,2)=="shelter");
    assert(play::apply(inside,"move,3196175")==std::string_view("wait"));
    for(int n=0;n<8;++n) {
        Tank t=inside;
        switch(n) {
            case 0:t.splash(102,99);break;
            case 1:assert(t.feedGroup());break;
            case 2:t.care.oxygen=18;break;
            case 3:t.care.rest=1;break;
            case 4:t.lagoon.shoal.age[9]=10;break;
            case 5:t.job.action=Action::Trim;t.job.zone=0;break;
            case 6:assert(t.fishGroup(0));break;
            case 7:t.state.waste=70;break;
        }
        t.advance(.03125f,{});
        assert(!t.visit.count && t.lagoon.shoal.fish()==8);
        if(n==1) {tick(t,15);assert(!t.crumbs.active && t.lagoon.shoal.energy==93);}
        if(n==4) {t.minuteGarden({});assert(t.lagoon.shoal.hatched==1);}
    }
    const auto snapshot=static_cast<const Snapshot&>(inside);
    Tank loaded;static_cast<Snapshot&>(loaded)=snapshot;
    assert(!loaded.visit.count && loaded.lagoon.shoal.fish()==8);
    for(int mode:{2,3}) {
        auto t=start;
        t.fishGroup(mode);
        t.hunts[0]={int8_t(t.visit.slots[0]),t.eco.genes[0].id};
        t.state.stock[0].growth=100;t.state.stock[0].fullness=30;
        assert(t.targetValid(0));
        t.advance(.03125f,{});
        assert(!t.visit.count && t.leadHunter()==0);
        t.school[t.hunts[0].prey]=inside.school[inside.visit.slots[0]];
        assert(!t.targetValid(0));
        t.advance(.03125f,{});assert(t.leadHunter()<0 && !t.lagoon.shoal.caught);
    }
    std::puts("PASS visit interruptions, cave lock, move, hatch, save and both hunting modes");
}

static void randomized() {
    for(unsigned seed=0;seed<16;++seed) {
        std::mt19937 rng(9371+seed);
        Tank t;t.care.found=3;
        for(int i=0;i<2000;++i) {
            const int op=rng()%13,id=op==12?0:op==0?rng()%12:op==5?rng()%4:op==10?rng()%3:rng()%6;
            const auto prev=t.lagoon.shoal.caught;
            const auto r=cmd(t,op,id,24+rng()%193,162+rng()%41);
            assert(r=="ok" || r=="invalid" || r=="occupied" || r=="wait" || r=="changed" || r=="clear" || r=="shelter");
            if(i%31==0)t.localCare(rng()%17);
            if(i%107==0) {
                Snapshot saved=t;t=Tank{};static_cast<Snapshot&>(t)=saved;
            }
            tick(t,1+rng()%4);
            const auto& group=t.lagoon.shoal;
            assert(group.caught>=prev && group.hatched+group.admitted==group.caught+group.fish());
            assert(t.sane(cityCount+1,t.album) && group.occupied()<=12 && group.nursery.wait<=Shoal::maxSavedWait);
            for(int j=0;j<5;++j) if(!t.planted(j))assert(!t.growth(j));
        }
    }
    std::puts("PASS ecology-sequences 16 x 2000");
}
int main() {
    setbuf(stdout,nullptr);preySize();ventilationAndSuction();simultaneousHunts();foodChain();garden();relocation();careLoops();displays();nursery();visits();randomized();
}
