// SPDX-License-Identifier: MIT
#include "play.hpp"
#include <cassert>
#include <string>

using namespace band;

static std::string packet(const Tank& tank, const std::string& command) {
    char token[10];
    std::snprintf(token,sizeof(token),"@%08x",unsigned(tank.roster));
    return command+token;
}

static void commit(Tank& t, const std::string& cmd, std::string_view result="ok") {
    const auto msg=packet(t,cmd);
    assert(play::dispatch(t,cmd) == std::string_view("changed"));
    assert(play::dispatch(t,msg)==result);
    const auto serial=t.roster;
    assert(play::dispatch(t,msg) == std::string_view("changed") && serial==t.roster);
}

static void advance(Tank& t, int ticks, Climate c={}) {
    for (int i=0;i<ticks;i++) t.advance(.03125f,c);
}

static void conflicts() {
    for (uint32_t seed:{0u,534500u,UINT32_MAX-2}) {
        Tank full;
        full.roster=seed;
        commit(full,"draw,41,80808001ff01");
        commit(full,"draw,42,80808001ff01");
        commit(full,"draw,43,80808001ff01","stored");
        Tank other=full;
        auto stale=packet(full,"erase,2");
        commit(full,"erase,2");
        commit(full,"draw,44,80808001ff01","stored");
        assert(play::dispatch(full,stale)==std::string_view("changed"));
        assert(full.album.drawings[2].name[0]=='D');
        commit(other,"visit,2");
        const int slot=play::occupied(other,2);
        assert(slot>=0);
        other.care.fish[slot].stress=57;
        const auto fish=other.eco.genes[slot].id;
        commit(other,"visit,2");
        commit(other,"visit,2");
        assert(other.care.fish[play::occupied(other,2)].stress==57);
        assert(other.eco.genes[play::occupied(other,2)].id==fish);
        Tank t;
        t.roster=seed;
        const auto id=t.eco.genes[1].id;
        commit(t,"refuge,0");
        stale=packet(t,"return,0");
        commit(t,"return,0");
        commit(t,"refuge,1");
        assert(play::dispatch(t,stale)==std::string_view("changed"));
        assert(t.refuge[0].gene.id==id);
        stale=packet(t,"refuge,0");
        commit(t,"refuge,0");
        commit(t,"draw,41,80808001ff01");
        assert(play::dispatch(t,stale)==std::string_view("changed"));
        assert(play::occupied(t,0)==0);
        commit(t,"handword,03c,000080ffff02");
        commit(t,"word,012000101,42,c0");
        assert(play::dispatch(t,"unword,00000001")==std::string_view("ok"));
        commit(t,"handword,13c,000080ffff02");
        assert(play::dispatch(t,"unword,00000001")==std::string_view("changed"));
        assert(t.floatingText.items[0].id==3);
        for (auto cmd:{"trim,1","move,3120199","garden,112","reset,0"})
            assert(play::dispatch(t,cmd)==std::string_view("changed"));
    }
    puts("PASS artwork replacement, double visit, resident identity, word IDs, retry and revision wrap");
}

static void care() {
    Tank t;
    t.setAuto(false);
    t.state.stock[0].health=39;
    t.care.fish[0].stress=77;
    auto id=t.eco.genes[0].id;
    assert(t.start(Action::Settle,0));
    commit(t,"refuge,0");
    assert(!t.care.cursor && t.job.action==Action::Idle);
    advance(t,3600*32);
    assert(t.refuge[0].fish.health==100 && !t.refuge[0].resident.stress);
    assert(t.history(id) && t.history(id)->lastRest==1);
    commit(t,"return,0");
    // New eggs may have occupied the original slot during convalescence.
    int found=0;
    for(int i=0;i<8;i++) if(t.eco.genes[i].id==id) {
        assert(t.care.fish[i].settling==60 && t.state.stock[i].health==100);
        ++found;
    }
    assert(found==1);
    Tank trim;
    trim.setAuto(false);
    advance(trim,30);
    trim.growth(2)=95;
    assert(trim.start(Action::Trim,2));
    advance(trim,159);
    assert(trim.growth(2)==95);
    advance(trim,1);
    assert(trim.growth(2)<95 && trim.jobAge()==5);
    advance(trim,63);
    assert(!trim.care.bed[2].leaves);
    advance(trim,1);
    assert(trim.care.bed[2].leaves && trim.jobAge()==7);
    Tank exchange;
    exchange.setAuto(false);
    advance(exchange,30);
    exchange.care.dissolved=64;
    assert(exchange.start(Action::Exchange));
    advance(exchange,127);
    assert(exchange.care.dissolved==64);
    advance(exchange,1);
    assert(exchange.care.dissolved==32 && exchange.jobAge()==4);
    Tank dirt;
    dirt.setAuto(false);
    dirt.addDirt(40,2);
    assert(dirt.sweep(Action::Vacuum));
    advance(dirt,6);
    dirt.addDirt(50,3);
    dirt.addDirt(195,3);
    advance(dirt,16*32);
    assert(!dirt.deposits.bottom[40] && dirt.deposits.bottom[50]==3 && dirt.deposits.bottom[195]==3);
    puts("PASS rehabilitation, settle cancellation, contact times, no sweeping fresh dirt");
}

static void changeDuringCare() {
    unsigned checks=0;
    for(int kind=1;kind<int(Action::Total);++kind) {
        const auto a=Action(kind);
        Tank source;
        source.setAuto(false);
        source.state.stock[0].fullness=10;
        source.state.stock[0].growth=a==Action::Nursery?10:100;
        source.care.fish[0].stress=52;
        source.care.water10=a==Action::Cool?290:210;
        source.care.dissolved=40;source.care.level=85;source.care.clog=55;
        source.care.bed[0].film=35;source.care.bed[0].plant=87;
        source.restorePositions();source.addDirt(33,22);source.deposits.shed(source.care,35);
        if(a==Action::Rescue) {source.state.stock={};source.care.fish={};source.eco.genes={};}
        assert(source.start(a,0) && source.job.action==a);
        // An empty-tank rescue has only two fry. A third arrival makes a transfer possible.
        if(a==Action::Rescue) {
            const auto rejected=packet(source,"refuge,0");
            assert(play::dispatch(source,rejected)==std::string_view("wait"));
            commit(source,"draw,41,80808001ff01");
            commit(source,"draw,42,80808001ff01");
        }
        const auto first=source.eco.genes[0].id,second=source.eco.genes[1].id;
        assert(first && second && first!=second);
        for(const int tick:{1,16,31,65}) {
            auto t=source;
            advance(t,tick);
            assert(t.job.action==a);
            // A meal swallowed before departure still belongs to the departing fish.
            const bool alreadyAte=t.dinerId==first;
            const auto meals=t.diary(first).meals;
            auto old=packet(t,"refuge,0");
            commit(t,"refuge,0");commit(t,"refuge,1");commit(t,"return,1");
            assert(t.eco.genes[0].id==second && t.refuge[0].gene.id==first);
            assert(play::dispatch(t,old)==std::string_view("changed"));
            assert(t.job.action==(a==Action::Settle?Action::Idle:a));
            for(auto& p:t.food) if(p.active) assert(p.eater!=0 && p.target!=0);
            advance(t,32*30);
            assert(t.job.action==Action::Idle && t.startedJobs==t.completedJobs);
            assert(t.eco.genes[0].id==second && t.refuge[0].gene.id==first);
            assert(t.journal.dates(*t.history(first)).rests==1 && t.journal.dates(*t.history(second)).rests==1);
            assert(t.journal.dates(*t.history(second)).visits==1);
            for(unsigned i=0;i<t.care.log.size();++i) {
                auto action=t.care.log[i].action;
                assert(action!=Action::Settle);
                if(action==Action::Feed || action==Action::Nursery) assert((t.journal.subjects[i]==first)==alreadyAte);
            }
            assert(t.history(first)->meals==meals);
            ++checks;
        }
    }
    std::printf("PASS reassignment during %d care actions, %u swaps with stale command and identity checks\n",
                int(Action::Total)-1,checks);
}

static void settleDiary() {
    const auto rests=[](const Tank& t,uint16_t id) {
        const auto* entry=t.history(id);
        return entry?int(t.journal.dates(*entry).rests):0;
    };
    for(int second=0;second<8;++second) {
        Tank t;t.setAuto(false);
        t.care.fish[0].stress=78;
        const auto id=t.eco.genes[0].id,other=t.eco.genes[1].id;
        assert(t.start(Action::Settle,0));
        advance(t,second*32);
        assert(!rests(t,id));
        auto interrupted=t;
        interrupted.setAuto(true);
        interrupted.care.oxygen=12;
        interrupted.inspect({});
        assert(interrupted.job.action==Action::Air && interrupted.deferred.action==Action::Settle);
        auto moved=interrupted;
        commit(moved,"refuge,0");
        commit(moved,"refuge,1");
        commit(moved,"return,1");
        assert(moved.eco.genes[0].id==other);
        advance(moved,24*32);
        assert(moved.deferred.action==Action::Idle && rests(moved,id)==1 && rests(moved,other)==1);
        assert(std::find(moved.journal.subjects.begin(),moved.journal.subjects.end(),other)==moved.journal.subjects.end());
        advance(interrupted,24*32);
        assert(interrupted.deferred.action==Action::Idle && rests(interrupted,id)==1);
        auto leaving=t;
        commit(leaving,"refuge,0");
        advance(leaving,10*32);
        assert(leaving.job.action==Action::Idle && !leaving.care.cursor && rests(leaving,id)==1);
        advance(t,(8-second)*32);
        assert(t.care.cursor==1 && t.journal.subjects[0]==id && rests(t,id)==1);
        assert(t.care.log[0].action==Action::Settle && t.care.fish[0].stress<78);
        t.state.seconds=86400;
        assert(t.start(Action::Settle,0));
        advance(t,8*32);
        assert(rests(t,id)==2 && t.history(id)->lastRest==2 && t.journal.dates(*t.history(id)).firstRest==1);
    }
    puts("PASS settle diary once at completion, oxygen resume, moved fish and cancellation at all 8 seconds");
}

static void meals() {
    Tank t;
    t.setAuto(false);
    t.state.stock[0].fullness=10;
    t.motion[0].turn=1;
    t.motion[0].x=120;
    t.motion[0].y=100;
    t.food[0]={120,100,true,0};
    advance(t,1);
    assert(t.state.stock[0].fullness==10 && !t.eco.meals);
    Tank low;
    low.setAuto(false);
    low.care.oxygen=23;
    assert(play::dispatch(low,"feed,120")==std::string_view("wait"));
    advance(low,1);
    assert(low.activity[0]==Activity::Surface);
    Tank feed;
    feed.setAuto(false);
    assert(play::dispatch(feed,"feed,120")==std::string_view("ok"));
    const auto flakes=[&]{return std::count_if(feed.food.begin(),feed.food.end(),[](auto p){return p.active;});};
    int count=flakes();
    commit(feed,"refuge,0");
    assert(count && flakes()==count);
    Tank group;
    group.setAuto(false);
    group.fishGroup(1);
    group.lagoon.shoal.energy=20;
    assert(group.feedGroup());
    advance(group,25*32);
    assert(group.care.cursor && group.journal.groupLog);
    for(int interrupt:{0,1,2}) {
        Tank a;a.setAuto(false);
        a.motion[0]={120,103,1};a.state.stock[0].fullness=33;
        a.food[0]={120+a.mouthReach(0),103,true,0};
        advance(a,2);
        assert(a.food[0].active && a.food[0].eater==0 && !a.eco.meals);
        if(!interrupt) commit(a,"refuge,0");
        if(interrupt==1) a.care.oxygen=10;
        if(interrupt==2) a.startled=.7f;
        advance(a,1);
        assert(a.food[0].active && a.food[0].eater<0 && !a.eco.meals);
    }
    puts("PASS oral contact, low oxygen, meal continuity and shoal log");
}

static void missions() {
    for (int kind=0;kind<4;++kind) {
        Tank t;
        Climate c;
        t.setAuto(false);
        t.state.seconds=86399;
        if(kind==1) t.care.oxygen=48;
        if(kind==2) c.sensors.lux=0;
        if(kind==3) t.care.level=70;
        advance(t,32,c);
        assert(t.journal.task==kind);
        if(!kind) continue;
        assert(!(t.eco.missions&2));
        c.sensors.lux=400;
        t.care.oxygen=88;
        t.care.level=100;
        advance(t,60*32,c);
        assert(t.eco.missions&2);
    }
    for (int setting:{0,2}) {
        Tank t;
        Climate c;
        c.sensors.lux=0;
        c.lamp=t.state.lamp=setting;
        advance(t,300*32,c);
        assert(t.lamp && t.lit(c));
        t.setAuto(false);
        assert(!t.lamp && !t.lit(c));
    }
    puts("PASS daily missions, darkness, sensor precedence and supplementary light");
}

static void filtration() {
    for (int mode=0;mode<4;++mode) {
        Tank t;
        auto& h=t.care;
        h.dissolved=60;
        if(mode==1) t.eco.biofilm=22;
        if(mode==2) h.clog=95;
        if(mode==3) h.oxygen=20;
        t.eco.cycle(h,2,false,8,30);
        assert(h.dissolved==(mode==0?60:61));
    }
    for (int mode=0;mode<3;++mode) {
        Tank t;
        t.setAuto(false);
        t.motion[0]={90,84,1};
        t.motion[0].turn=1;
        t.state.stock[0].fullness=mode==0?72:45;
        t.state.stock[0].digestion=mode==1?8:0;
        t.state.stock[1].fullness=52;
        t.motion[1]={200,112,1};
        for(int i=2;i<8;i++) t.state.stock[i].fullness=100;
        t.food[0]={90+t.mouthReach(0),84,true,1};
        advance(t,1);
        assert(t.food[0].active && (t.food[0].eater==0)==(mode==2));
        advance(t,8);
        assert(t.food[0].active==(mode!=2));
    }
    puts("PASS filtration limited by oxygen, maturity and flow, interception limited by appetite");
}

static void interruptedWater() {
    for(int frame:{16,48,80,112,144,176,208,240}) for(bool repeat:{false,true}) {
        Tank t;t.care.dissolved=30;t.care.level=100;
        assert(t.start(Action::Exchange));
        int lowest=100;
        bool interrupted=false,resumed=false,again=false;
        for(int i=0;i<32*48;++i) {
            if(i==frame) t.care.oxygen=12;
            if(interrupted && t.job.action==Action::Exchange) {
                resumed=true;
                if(repeat && !again) {t.care.oxygen=12;again=true;}
            }
            advance(t,1);
            lowest=std::min(lowest,int(t.care.level));
            interrupted|=t.job.action==Action::Air;
        }
        int events=0;
        for(auto e:t.care.log) events+=e.action==Action::Exchange;
        // At 7.5 s the last refill tick precedes the next one-second inspection.
        // A completed exchange must not resume or take another portion of water.
        assert(interrupted && events==1);
        assert(resumed==(frame<240) && again==(repeat && frame<240));
        assert(lowest==85 && t.care.level==100 && t.care.dissolved==15);
    }
    puts("PASS interrupted exchange at 8 timings, one or two oxygen alarms");
}

static void feedback() {
    Tank t;UI ui;NetworkView net{};Climate c{};SoundLog sounds{};
    Live live{ui,net,c,sounds,0,-1,nullptr};
    const auto send=[&](const char* p){return std::string_view(play::dispatch(t,p,&live));};
    assert(send("song,0@123456789abcdef0")=="ok");
    const auto before=t.queued;
    assert(send("song,0@123456789abcdef0")=="ok" && t.queued==before);
    assert(send("song,1@123456789abcdef0")=="changed" && t.queued==before);
    assert(send("song,0@123456789abcdef1")=="ok" && t.queued==before+1);
    assert(send("song,0@0000000000000000")=="invalid");
    net.play.session=0x12345678;
    const char* pending="song,2@1111111111111111:1234567800000002";
    assert(send(pending)=="ok" && send(pending)=="ok" && t.waitingCount==1);
    for(int i=0;i<17;++i) {
        t.showTicks=0;
        char message[56];
        std::snprintf(message,sizeof(message),"song,1@00220222%08x:12345678%08x",i,ui.nextReceipt);
        assert(send(message)=="ok");
    }
    assert(send(pending)=="changed" && ui.nextReceipt==20);
    ui={};net.play.session++;
    assert(send(pending)=="changed" && !ui.nextReceipt);
    assert(send("song,0@1111111111111111:123456790000000z")=="invalid");
    assert(!play::needsSave("song,1","ok") && !play::needsSave("knock,40,125","ok"));
    assert(play::needsSave("refuge,0","ok") && play::needsSave("draw,41","stored"));
    for(auto p:{"knock,80,240","knock,80,","knock,,0","knock,80,-1","knock,4,5,6"}) assert(send(p)=="invalid");
    t.fishGroup(1);t.setAuto(false);
    advance(t,96);
    for(int x:{0,119,239}) for(int y:{0,121,239}) {
        const auto msg="knock,"+std::to_string(x)+","+std::to_string(y);
        assert(send(msg.c_str())=="ok" && t.knockAt==x && t.knockY==y);
        assert(send("knock,10,90")=="wait");
        advance(t,64);
    }
    for(int k=0;k<30;++k) {
        auto pos=t.motion[0];
        t.splash(int(pos.x),int(pos.y));
        assert(t.care.fish[0].stress<=60);
        advance(t,64);
    }
    assert(t.state.stock[0].health==100);
    puts("PASS tap coordinates, cooldown, stress, song replay and explicit repeats");
}

static void diaryAndTargets() {
    Tank t;t.setAuto(false);
    const auto id=t.eco.genes[0].id;
    t.mealFor(id);
    commit(t,"refuge,0");
    for(auto draw:{"draw,41,80808001ff01","draw,42,80808001ff01","draw,43,80808001ff01"})commit(t,draw);
    t.state.seconds=86401;
    commit(t,"return,0");
    auto entry=t.history(t.refuge[0].gene.id);
    assert(entry && entry->lastRest==2 && t.count(Life::Fish)==8);
    const auto dates=t.journal.dates(*t.history(id));
    assert(dates.firstMeal==1 && dates.firstRest==1 && dates.returned==2 && dates.rests==1 && dates.visits==1);
    Tank grown;grown.setAuto(false);grown.lamp=true;grown.state.stock[0].growth=24;
    for(unsigned day=1;day<=5;++day) {
        grown.state.seconds=(day-1)*86400+14;
        grown.state.stock[0].growth=std::array<int,5>{24,49,64,74,99}[day-1];
        grown.second({});
    }
    auto record=grown.history(grown.eco.genes[0].id);
    const auto& milestones=grown.journal.dates(*record);
    assert(milestones.growth25==1 && milestones.growth50==2 && record->adultDay==3 &&
           milestones.growth75==4 && milestones.fullSize==5);
    Tank u;u.setAuto(false);u.state.seconds=86399;u.care.oxygen=0;u.care.clog=100;
    advance(u,32);
    assert(u.journal.task==1 && u.start(Action::Air));
    advance(u,8*32);
    assert(u.care.oxygen==56 && !(u.eco.missions&2));
    u.care.oxygen=75;advance(u,60*32);assert(u.eco.missions&2);
    u.care.level=60;advance(u,60*32);assert(u.journal.task==1 && (u.eco.missions&2));
    Tank day;day.setAuto(false);day.care.level=60;advance(day,60*32);
    assert(day.journal.task==3);
    day.care.oxygen=37;advance(day,60*32);
    assert(day.journal.task==1 && !(day.eco.missions&2));
    puts("PASS full swap diary, oxygen target, changed needs and retained credit");
}

static void adaptiveTasks() {
    Tank t;t.setAuto(false);
    for(auto& f:t.state.stock) f.life=Life::Empty;
    for(int i=0;i<Garden::capacity;++i) t.setRoot(i,Garden::empty,t.location(i));
    t.care.oxygen=41;t.state.seconds=59;t.second({});
    assert(t.journal.valid() && t.careTask()==1 && (t.journal.task>>2)==3);
    const auto shells="shell,"+std::to_string(t.care.shell);
    assert(play::apply(t,shells)==std::string_view("ok") && !(t.eco.missions&4));
    assert(t.plantAvailable(0) && (t.eco.missions&4));
    assert(t.feed() && (t.eco.missions&1) && !(t.eco.missions&2));
    t.care.oxygen=97;t.state.seconds=119;t.second({});
    assert(t.eco.missions==7 && t.eco.completedDays==1 && (t.journal.task>>2)==3);
    t.habitatsChanged();assert(t.eco.completedDays==1);
    t.state.seconds=86399;t.second({});
    assert(!t.eco.missions && !(t.journal.task>>2));
    puts("PASS empty tank and bare garden missions, earned credit, midnight reset");
}

int main() {
    adaptiveTasks();
    interruptedWater();
    feedback();
    diaryAndTargets();
    filtration();
    conflicts();
    care();
    changeDuringCare();
    settleDiary();
    meals();
    missions();
}
