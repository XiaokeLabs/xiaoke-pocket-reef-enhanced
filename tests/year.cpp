// SPDX-License-Identifier: MIT
// Advance the real aquarium. The decade replay retains every simulated
// second and uses four steps per second during care or falling material.
#include "play.hpp"
#include "rhythm.hpp"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace band {
struct RhythmLongRunTest {
    static void run() {
        Rhythm stale;
        stale.tick_=2147483700ull;
        stale.historyCount_=2;
        stale.history_[0]=stale.tick_-50;
        stale.history_[1]=stale.tick_-2147483651ull;
        stale.acceptOnset();
        assert(stale.pose()==-1);

        constexpr uint64_t decade=31536000000ull; // 10 ms blocks
        Rhythm tone;
        tone.tick_=decade+25;
        tone.dancing_=true;
        assert(tone.pose()==128);

        // Compare detection block by block with the initial clock on either
        // side of the old rollover and near the ten-year mark.
        for(auto initial:{(uint64_t(1)<<32)-400,decade-400}) {
            Rhythm baseline,aged;
            aged.tick_=initial;
            std::array<int16_t,Rhythm::blockSize> pcm{};
            for(int block=0;block<220;++block) {
                baseline.listen(pcm.data());aged.listen(pcm.data());
            }
            for(int block=0;block<450;++block) {
                for(int i=0;i<Rhythm::blockSize;++i) {
                    const double t=(block%50)*.01+i/16000.;
                    pcm[i]=int16_t(1850*std::exp(-t*25)*std::sin(6.283185*96*t));
                }
                const bool normalKnock=baseline.listen(pcm.data());
                assert(normalKnock==aged.listen(pcm.data()) && baseline.pose()==aged.pose());
            }
            assert(aged.pose()>=0);
            pcm.fill(0);
            for(int block=0;block<200;++block) aged.listen(pcm.data());
            assert(aged.pose()==-1);
        }
    }
};
}
using namespace band;

namespace {
constexpr uint32_t daySeconds=86400,yearDays=365;
struct Observation {
    unsigned oxygen=100,health=100,fish=8,group=12,parents=12,low=0,emptySeconds=0,
             longestRecovery=0,streak=0,lastCatch=0;
    uint64_t fishSeconds=0;
    unsigned localClutches=0,nurseryClutches=0,previousEggs=0;
    uint32_t samples=0;
    void sample(const Tank& t) {
        assert(t.state.seconds==samples);
        ++samples;
        const auto& s=t.lagoon.shoal;
        oxygen=std::min(oxygen,unsigned(t.care.oxygen));
        low+=t.care.oxygen<40;
        if(!s.enabled) return;
        const unsigned current=s.fish();
        const unsigned eggs=s.eggs();
        if(eggs>previousEggs) {
            if(s.nursery.supplied) {
                assert(eggs==4 && s.nursery.wait);
                ++nurseryClutches;
            } else ++localClutches;
        }
        previousEggs=eggs;
        fishSeconds+=current;
        if(!current) {
            ++emptySeconds;++streak;longestRecovery=std::max(longestRecovery,streak);
            assert((s.eggs() && s.hatchMinutes()) || (s.mode==2 && s.nursery.wait));
        } else streak=0;
        assert(s.nursery.current() && s.nursery.wait<=Shoal::broodMinutes);
        if(s.caught!=lastCatch) {
            const auto caughtAt=s.lastCatch.until-86400u;
            const unsigned captures=s.caught-lastCatch;
            assert(captures<=t.hunts.size() && s.mode==2 && s.clock-caughtAt<=1 && t.farewell.active());
            lastCatch=s.caught;
        } else if(t.state.seconds%60!=0) return;
        group=std::min(group,current);
        parents=std::min(parents,unsigned(s.parents()));
        assert(s.occupied()<=12 && s.valid() && s.admitted+s.hatched==s.caught+current);
        fish=std::min(fish,unsigned(t.count(Life::Fish)));
        for(const auto& a:t.state.stock) if(a.life==Life::Fish) health=std::min(health,unsigned(a.health));
    }
} observations;

void runTo(Tank& tank,const Climate& climate,uint32_t target,bool accelerated=false) {
    assert(target>=tank.state.seconds);
    while(tank.state.seconds<target) {
        const bool active=tank.job.action!=Action::Idle ||
            std::any_of(tank.food.begin(),tank.food.end(),[](const auto& p){return p.active;}) ||
            std::any_of(tank.droppings.begin(),tank.droppings.end(),[](const auto& p){return p.active;});
        const auto before=tank.state.seconds;
        tank.advance(tank.leadHunter()>=0?.0625f:accelerated && !active?1.f:.25f,climate);
        if(tank.state.seconds!=before) observations.sample(tank);
    }
    assert(tank.state.seconds==target && tank.elapsed<Tank::animationPeriod);
}
void action(Tank& tank,const std::string& command) {
    auto result=std::string_view(play::apply(tank,command));
    if(result!="ok") {
        std::fprintf(stderr,"At %u %s: %.*s\n",tank.state.seconds,command.c_str(),int(result.size()),result.data());
        std::abort();
    }
}
struct Metrics {
    int fish=8,health=100,oxygen=100,load=0;
    void observe(const Tank& tank) {
        fish=std::min(fish,tank.count(Life::Fish));
        oxygen=std::min(oxygen,int(tank.care.oxygen));
        load=std::max(load,int(tank.care.dissolved));
        assert(tank.sane(cityCount+1,tank.album));
        for(const auto& f:tank.state.stock) if(f.life==Life::Fish) health=std::min(health,int(f.health));
        for(auto m:tank.motion) assert(std::isfinite(m.x) && std::isfinite(m.y));
    }
};

uint32_t manualVisit(Tank& tank,const Climate& climate,bool byAppetite=false) {
    uint32_t swallowed=0;
    const auto finish=[&](const std::string& command,int seconds) {
        action(tank,command);runTo(tank,climate,tank.state.seconds+seconds);
        assert(tank.job.action==Action::Idle);
    };
    auto& care=tank.care;
    if(care.oxygen<90) finish("service,6",10);
    if(care.water10<220) finish("service,4",10);
    if(care.water10>280) finish("service,5",10);
    if(care.level<96) finish("service,11",10);
    if(care.clog>=32) finish("service,8",10);
    if(care.dissolved>38) finish("service,10",10);
    if(byAppetite) {
        if(care.dissolved>=20) finish("service,7",10);
        if(care.bed[0].leaves || care.bed[1].leaves || care.bed[2].leaves)
            finish("sweep,14",27);
        for(int i=3;i<Garden::capacity;++i) if(tank.planted(i) && tank.growth(i)>=80 && !tank.guardedRoot(i)) {
            assert(tank.start(Action::Trim,i));runTo(tank,climate,tank.state.seconds+10);
        }
        if(tank.lagoon.shoal.energy<55) tank.feedGroup();
    }
    if(tank.state.waste>=(byAppetite?1:10)) finish("sweep,9",27);
    for(int z=0;z<3;++z) if(care.bed[z].plant>=80 && !tank.guardedRoot(z)) finish("trim,"+std::to_string(z),10);
    for(int portion=0;portion<3 && tank.hungriest()>=0;++portion) {
        if(byAppetite && tank.state.stock[tank.hungriest()].fullness>45) break;
        // Count only the drops created by this command. An inactive old
        // pellet can still carry its previous eater until its slot is reused.
        const auto before=tank.eco.meals;
        action(tank,"feed,120");
        const auto drops=tank.food;
        runTo(tank,climate,tank.state.seconds+91);
        assert(tank.job.action==Action::Idle);
        uint32_t offered=0,eaten=0;
        for(size_t i=0;i<drops.size();++i) if(drops[i].active) {
            ++offered;
            const auto& p=tank.food[i];
            assert(!p.active);
            if(p.eater>=0) {
                assert(p.pull==1.f && unsigned(p.eater)<tank.state.stock.size());
                ++eaten;
            }
        }
        assert(offered>=1 && offered<=3 && tank.eco.meals==before+eaten);
        swallowed+=eaten;
    }
    return swallowed;
}

void runYears(const char* scenario,uint32_t years) {
    const bool seasonal=std::strcmp(scenario,"seasonal")==0;
    const bool manual=std::strcmp(scenario,"manual")==0;
    assert(seasonal || manual || std::strcmp(scenario,"offline")==0);
    Tank tank;
    Climate climate{};
    if(const char* seed=std::getenv("REEF_SEED"))
        tank.lagoon.shoal.seedOnce(uint32_t(std::strtoul(seed,nullptr,10)));
    const auto stream=tank.lagoon.shoal.streamId();
    unsigned restartCount=0;
    if(manual) action(tank,"auto,0");
    else if(seasonal) {
        action(tank,"draw,41,8080c0018801");
        action(tank,"word,012000101,42,c0");
        action(tank,"handword,03a,018080ef7806");
        action(tank,"handword,53c,058080debe01");
    }
    const bool natural=std::getenv("REEF_NATURAL")!=nullptr;
    const bool expanded=natural || std::getenv("REEF_ECOLOGY")!=nullptr;
    if(expanded) {
        tank.fishGroup(3);
        assert(tank.gardenEdit(0,4,{87,199})==std::string_view("ok"));
        assert(tank.gardenEdit(0,3,{178,199})==std::string_view("ok"));
    }
    observations.sample(tank);
    const uint32_t days=yearDays*years;
    const char* span=years==1?"annual":"decade";
    Metrics metrics;
    uint32_t swallowed=0;
    for(uint32_t day=0;day<days;++day) {
        if(day && day%365==0) {
            std::printf("year %u births=%u caught=%u empty-s=%u\n",day/365,tank.lagoon.shoal.hatched,observations.lastCatch,observations.emptySeconds);
            std::fflush(stdout);
        }
        if(seasonal && day%30==0) {
            action(tank,day/30%2?"skin,0":"skin,1");
            tank.setAutoDance(day/30%3!=0);
        }
        const auto beforeForaging=tank.eco.cleaners[1].meals;
        if(expanded && !natural && day%30==0) tank.fishGroup(1+(day/30)%3);
        if(seasonal) {
            constexpr int roomTemp[]={75,105,195,241,275,333,377,357,292,234,158,96};
            climate.sensors.temperature10=roomTemp[((day%yearDays)*12)/yearDays];
            climate.sensors.lux=(day/7)%2?0:480;
            climate.weather.wind={2.f+int(day%11),5.f+int(day%14),int(day*19%360)};
        }
        const auto mealsBefore=tank.eco.meals;
        const auto catchesBefore=tank.lagoon.shoal.caught;
        if(manual) action(tank,"shell,"+std::to_string(tank.care.shell));
        for(unsigned hour=0;hour<24;++hour) {
            if(manual) swallowed+=manualVisit(tank,climate,expanded);
            runTo(tank,climate,day*daySeconds+(hour+1)*3600,years>1);
            metrics.observe(tank);
            if(expanded) {
                const auto& s=tank.lagoon.shoal;
                assert(s.occupied()<=12 && (s.occupied()>=2 || (s.mode==2 && s.nursery.wait)));
                assert(s.admitted+s.hatched==s.caught+unsigned(s.fish()));

            }
        }
        if(seasonal) {
            assert(tank.floatingText.valid() && tank.album.drawings[0].scaleIndex()==8);
            assert(tank.floatingText.items[0].text()=="B");
            for(unsigned slot:{1u,2u}) {
                const auto& word=tank.floatingText.items[slot];
                assert(word.handwritten() && word.width==(slot==1?38:60) && word.height==(slot==1?58:60) &&
                       word.pointCount()==2 && word.id==slot+1);
                const auto pos=textPosition(word,slot,tank.elapsed,20,-11);
                assert(pos.x-word.width*.5f>=20 && pos.x+word.width*.5f<=220);
            }
        }
        if(seasonal && (day+1)%7==0) {
            // Simulate a power cycle. Persisted ecosystem and creations load.
            // No game seconds elapse during shutdown.
            const Snapshot saved=tank;
            Tank boot;
            boot.album=tank.album;boot.floatingText=tank.floatingText;boot.journal=tank.journal;
            static_cast<Snapshot&>(boot)=saved;
            assert(boot.state.seconds==tank.state.seconds && boot.sane(cityCount+1,boot.album));
            assert(boot.care.automatic && boot.album.drawings[0].size==2 &&
                   boot.floatingText.items[0].text()=="B" && boot.album.drawings[0].scaleIndex()==8 &&
                   boot.floatingText.items[1].width==38 && boot.floatingText.items[2].width==60);
            assert(boot.eco.neon()==tank.eco.neon() && boot.autoDanceEnabled()==tank.autoDanceEnabled());
            tank=boot;++restartCount;
        }
        if(manual) {
            // Hunting can replace manual food. Each day must still account
            // for actual intake without double-counting successful catches.
            assert(tank.eco.meals==swallowed);
            assert(tank.eco.meals>mealsBefore || tank.lagoon.shoal.caught>catchesBefore);
        }
        if(expanded && manual) {
            // Hourly removal leaves a variable amount for the shrimp. Check
            // daily activity and the five-minute upper bound, including wrap.
            const auto after=tank.eco.cleaners[1].meals;
            assert(after>beforeForaging && after-beforeForaging<=daySeconds/300);
        }
        const uint32_t sampleDays=years==1?30:365;
        if((day+1)%sampleDays==0 || day+1==days) {
            std::printf("PERIOD %s day=%u fish=%d health-min=%d oxygen-min=%d dissolved-max=%d feedings=%u "
                        "shrimp-meals=%u completed=%u\n",scenario,day+1,tank.count(Life::Fish),metrics.health,metrics.oxygen,
                        metrics.load,tank.eco.meals,tank.eco.cleaners[1].meals,tank.eco.completedDays);
            std::fflush(stdout);
        }
    }
    assert(tank.state.seconds==days*daySeconds && tank.count(Life::Fish)==8 && metrics.fish>=6);
    // Human-paced checks allow temporary stress before the next visit.
    assert(metrics.health>=(manual?85:95) && metrics.oxygen>=(manual?20:30) && metrics.load<85);
    for(const auto& fish:tank.state.stock) assert(fish.life==Life::Fish && fish.health>=90);
    assert(tank.eco.hatched>=1 && tank.eco.trimmed && tank.eco.cleaners[0].meals && tank.eco.cleaners[1].meals);
    if(manual) {
        assert(tank.foundShells()==days && tank.eco.completedDays==days);
        assert(swallowed && tank.eco.meals==swallowed);
        if(!expanded) assert(tank.eco.meals>50000u*years);
        if(!expanded) assert(tank.eco.cleaners[1].meals>65535u*years);
        if(years>1) assert(tank.eco.cleaners[1].meals>65535);
        // Independently stress the production counter with an uninterrupted
        // food supply. An empty substrate must never count as a meal.
        Tank control;
        auto& shrimp=control.eco.cleaners[1];
        for(uint32_t minute=1;minute<=days*1440u;minute++) {
            auto& dirt=control.care.bed[shrimp.zone].dirt;
            dirt=1;
            const auto before=shrimp.meals;
            control.eco.forage(control.care,1,minute);
            assert(shrimp.meals==before+1u-dirt);
        }
        assert(shrimp.meals>65535u*years);
        const auto total=shrimp.meals;
        for(auto& bed:control.care.bed) bed.dirt=0;
        for(int minute=1;minute<=1440;minute++) control.eco.forage(control.care,1,minute);
        assert(shrimp.meals==total);
        std::printf("PASS sustained shrimp counter=%u years=%u empty-day-increments=0\n",total,years);
    }
    if(seasonal) assert(restartCount==days/7);
    assert(observations.samples==days*daySeconds+1 && stream==tank.lagoon.shoal.streamId());
    std::printf("CLOCK samples=%u stream=%u oxygen-min=%u seconds-below-40=%u\n",
                observations.samples,unsigned(stream),observations.oxygen,observations.low);
    if(expanded) {
        auto& s=tank.lagoon.shoal;
        const auto& o=observations;
        assert(o.lastCatch==s.caught && o.health>=(manual?85u:95u) && o.fish>=6 && o.oxygen>=(manual?20u:30u));
        if(natural) assert(o.nurseryClutches && o.localClutches && o.longestRecovery<3600);
        std::printf("CLUTCH residents=%u nursery=%u\n",o.localClutches,o.nurseryClutches);
        std::printf("GROUP min=%u parents=%u hatched=%u caught=%u escaped=%u main-min=%u health-min=%u "
                    "oxygen-min=%u seconds-below-40=%u empty-s=%u longest-s=%u mean-school=%.2f\n",
                    o.group,o.parents,s.hatched,s.caught,s.escaped,o.fish,o.health,o.oxygen,o.low,
                    o.emptySeconds,o.longestRecovery,o.fishSeconds/double(days*daySeconds));
        std::fflush(stdout);
        assert(s.hatched && s.caught && s.escaped && s.hatched+s.admitted==s.caught+unsigned(s.fish()));
    }
    std::printf("PASS %s-%s days=%u fish=%d lowest-health=%d lowest-oxygen=%d restarts=%u "
                "meals=%u shrimp-meals=%u challenges=%u shells=%u\n",span,scenario,days,tank.count(Life::Fish),metrics.health,
                metrics.oxygen,restartCount,tank.eco.meals,tank.eco.cleaners[1].meals,tank.eco.completedDays,tank.foundShells());
}

void creativeBoundaries() {
    const std::array<int,6> expected{38,43,47,50,55,60};
    const std::array<int,6> adultWidths{34,39,42,45,50,54};
    for(unsigned tier=0;tier<expected.size();++tier) {
        Tank tank;
        char draw[64];
        std::snprintf(draw,sizeof(draw),"draw,41,1000%02xf0ff01",128+((3+tier)<<3));
        action(tank,draw);
        const auto& artwork=tank.album.drawings[0];
        assert(artwork.valid() && artwork.scaleIndex()==3+tier);
        assert(std::abs(224*artwork.fit(100).scale+2-adultWidths[tier])<.001f);
        assert(artwork.fit(25).scale<artwork.fit(50).scale &&
               artwork.fit(50).scale<artwork.fit(75).scale &&
               artwork.fit(75).scale<artwork.fit(100).scale);
        const auto stock=tank.count(Life::Fish);
        action(tank,"handword,"+std::to_string(tier)+"3c,000080ffff02");
        const auto& word=tank.floatingText.items[0];
        assert(word.handwritten() && word.valid() && word.width==expected[tier] && word.height==60);
        const auto origin=textPosition(word,0,0,20,11);
        const auto shifted=textPosition(word,0,3,20,11);
        const auto wrap=textPosition(word,0,Tank::animationPeriod,20,11);
        assert(std::abs(origin.x-shifted.x)>1 && std::abs(origin.x-wrap.x)<.01f &&
               std::abs(origin.y-wrap.y)<.01f && shifted.y+word.height*.5f<=190);
        assert(tank.count(Life::Fish)==stock);
        assert(std::string_view(play::apply(tank,"handword,63c,000080ffff02"))=="invalid");
        assert(std::string_view(play::apply(tank,"handword,03d,000080ffff02"))=="invalid");
        assert(std::string_view(play::apply(tank,"handword,03c,000000ffff02"))=="invalid");
        action(tank,"unword,00000001");
        assert(!word.id && tank.count(Life::Fish)==stock);
    }
    Tank full;
    std::string points="000080";
    for(unsigned i=1;i<96;++i) points+="ff8006";
    for(unsigned i=0;i<4;++i) {
        const std::string command="draw,414141414141414141414141414141414141414141414141,"+points;
        const std::string_view result=play::apply(full,command);
        assert(result=="ok" || result=="stored");
    }
    for(unsigned i=0;i<3;++i) action(full,"handword,53c,"+points);
    assert(std::string_view(play::apply(full,"handword,53c,"+points))=="textfull");
    UI ui;NetworkView net;Climate climate;SoundLog sound;
    Live live{ui,net,climate,sound,0,-1,nullptr};
    char json[play::replyLimit];
    assert(play::describe(full,json,sizeof(json),&live));
    assert(std::strstr(json,points.c_str()));
    std::puts("PASS creative-boundaries all six sizes, fish growth, fixed handwriting, capacity and full state");
}

void boundaries(unsigned elapsedDays=366) {
    Tank tank;
    tank.setAuto(false);
    tank.care.water10=215;
    tank.elapsed=Tank::animationPeriod-.04f;
    assert(tank.start(Action::Heat));
    for(int i=0;i<120;++i)tank.advance(.03f,{});
    assert(tank.elapsed<4 && tank.jobAge()>3.59f && tank.jobAge()<3.61f && tank.care.water10>215);
    for(int i=0;i<240;++i)tank.advance(.03f,{});
    assert(tank.care.water10==250 && tank.job.action==Action::Idle);
    for(unsigned day=1;day<=elapsedDays;++day) {
        // Drive the day boundary using the same minute update as an open tank.
        tank.state.seconds=day*daySeconds-1;
        tank.eco.mission(0);tank.eco.mission(1);tank.eco.mission(2);tank.eco.mission(2);
        tank.second({});
        assert(tank.eco.completedDays==day && tank.eco.missions==0);
    }
    tank.eco.meals=65535;
    Ecosystem::increment(tank.eco.meals);
    assert(tank.eco.meals==65536);
    Habitat feeding;
    tank.eco.cleaners[1]={2,70,0,65535};
    feeding.bed[2].dirt=3;
    tank.eco.forage(feeding,1,10);
    assert(tank.eco.cleaners[1].meals==65536);
    assert(tank.enqueue(0) && tank.enqueue(2));
    for(int i=0;i<12;++i)tank.second({});
    assert(tank.song==2 && tank.showTicks);
    // Normal clock updates, rhythm, sound event ages and JSON remain valid
    // after 49.7 days when a 32-bit millisecond counter would roll over.
    constexpr uint64_t at=uint64_t(1)<<32;
    UI ui;NetworkView net;Climate climate;SoundLog sound;
    sound.add(at-150,Sound::Wash);sound.add(at+20,Sound::Wiper);
    Live live{ui,net,climate,sound,at+60,-1,nullptr};
    char json[play::replyLimit];
    assert(play::describe(tank,json,sizeof(json),&live));
    assert(std::strstr(json,"\"ms\":4294967356") && std::strstr(json,("\"days\":"+std::to_string(elapsedDays)).c_str()) &&
           std::strstr(json,"[1,210,1]") && std::strstr(json,"[2,40,16]") &&
           std::strstr(json,",65536,"));
    if(elapsedDays==366) {
        std::puts("PASS annual-boundaries animation, active care, day 366, counter widths and milliseconds");
        return;
    }
    RhythmLongRunTest::run();
    creativeBoundaries();

    Key key;
    assert(key.sample(true,uint32_t(at-20),3000)==Press::None);
    assert(key.sample(true,uint32_t(at+11),3000)==Press::None);
    assert(key.sample(true,uint32_t(at+3011),3000)==Press::Long);
    assert(key.sample(false,uint32_t(at+3020),3000)==Press::None);
    assert(key.sample(false,uint32_t(at+3052),3000)==Press::None);

    Tank family;
    family.eco.sequence=65535;
    family.eco.visitors[2].id=9;
    family.eco.visitors[2].mother=10;
    family.eco.held[1].id=11;
    family.refuge[0]={Tank::fry(),{},Gene{12,13,14}};
    action(family,"draw,41,808080018801");
    assert(family.eco.genes[play::occupied(family,0)].id==15);
    assert(family.sane(cityCount+1,family.album));
    std::puts("PASS decade-boundaries day 3650, old audio and key clock limits, and genealogy ID reuse");
}
}

int main(int argc,char** argv) {
    assert(argc==2 || (argc==3 && std::strcmp(argv[2],"10")==0));
    if(std::strcmp(argv[1],"boundaries")==0)boundaries(argc==3?3650:366);
    else runYears(argv[1],argc==3?10:1);
}
