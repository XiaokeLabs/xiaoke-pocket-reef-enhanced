// SPDX-License-Identifier: MIT
// Reproducible paired trials: hold identity and time fixed while changing one
// stimulus. Attempt counts are distinct from successful captures.
#include "play.hpp"
#include "frame_stats.hpp"
#include "weather.hpp"
#include <cassert>
#include <cstdio>
#include <string>
using namespace band;

static void contexts() {
    assert(dayOfForecast(nullptr)==-1 && dayOfForecast("2026-13-04")==-1);
    assert(dayOfForecast("2026-01-01T01:00")==0 && dayOfForecast("2026-12-31T01:00")==364);
    assert(dayOfForecast("2024-02-29")==58 && dayOfForecast("2024-03-01")==59);
    assert(dayOfForecast("2026-02-29")==-1 && dayOfForecast("2100-02-29")==-1);
    assert(dayOfForecast("2000-02-29")==58 && dayOfForecast("2026-04-31")==-1);
    Weather w;
    assert(parseWeather(R"({"current":{"time":"2026-07-20T12:00","temperature_2m":28,"is_day":1,"weather_code":1}})",w));
    assert(w.yearDay==200);
    Tank t;t.setAuto(false);t.fishGroup(3);
    for(auto& a:t.state.stock){a=Tank::fry();a.growth=84;a.fullness=38;}
    for(int i=0;i<8;++i)t.eco.genes[i].shape=i;
    for(int k=0;k<5;++k)t.setRoot(k,Garden::empty,{});
    t.eco.places[3]={28,199};
    auto planted=t;
    for(int k=0;k<3;++k) {
        planted.setRoot(k,k,{uint8_t(56+k*35),198});planted.growth(k)=90;
    }
    t.forecastDay=planted.forecastDay=200;
    unsigned long long trials=0;
    for(int kind=0;kind<speciesCount;++kind) {
        const int i=kind%8;
        t.eco.genes[i].shape=kind;
        unsigned energyWinter=0,energySummer=0,open=0,cover=0,food=0,sated=0;
        unsigned stressed=0,calm=0,attempts=0;
        uint64_t expected=0;
        for(int seed=0;seed<64;++seed) {
            auto& g=t.eco.genes[i];
            g.id=uint16_t(1+i+seed*8+512*(kind/8));g.temper=seed%4;g.home=seed%3;
            planted.eco.genes[i]=g;
            t.state.seconds=planted.state.seconds=uint32_t(seed)*4932371;
            auto& a=t.state.stock[i];
            a.fullness=38;
            const auto summer=t.response(i);
            energySummer+=summer.energy;
            t.forecastDay=18;energyWinter+=t.response(i).energy;t.forecastDay=200;
            const auto dense=planted.response(i);
            cover+=dense.territorial;open+=summer.territorial;
            t.care.fish[i].stress=55;stressed+=t.response(i).bold;
            t.care.fish[i].stress=0;calm+=t.response(i).bold;
            a.fullness=100;sated+=t.response(i).huntingDrive();
            uint32_t prev=0;
            for(int fullness=100;fullness>=0;--fullness) {
                a.fullness=fullness;
                const auto p=t.response(i);
                const auto odds=Shoal::huntingOdds(fullness,p.huntingDrive());
                assert(fullness==100?odds==0:odds>prev);
                prev=odds;++trials;
            }
            food+=t.response(i).huntingDrive();
            auto& group=t.lagoon.shoal;group.mode=2;
            for(unsigned n=0;n<4096;++n){
                group.clock=seed*4096+n;
                attempts+=group.seeksPrey(g.id,38,summer.huntingDrive());
                expected+=Shoal::huntingOdds(38,summer.huntingDrive());
            }
            a.fullness=38;
            auto swapped=t;
            std::swap(swapped.eco.genes[i],swapped.eco.genes[7-i]);
            std::swap(swapped.state.stock[i],swapped.state.stock[7-i]);
            assert(swapped.response(7-i).ratings()==summer.ratings());
            assert(summer.ratings()==t.response(i).ratings());
        }
        const double mean=expected/1.e6;
        assert(attempts && std::abs(attempts-mean)<5*std::sqrt(mean));
        assert(energySummer>energyWinter && cover>open && food>sated && calm>stressed);
        std::printf("species=%d N=64 summer/winter=%u/%u shelter/open=%u/%u hungry/full=%u/%u attempts=%u expected=%.1f\n",
            kind,energySummer,energyWinter,cover,open,food,sated,attempts,mean);
    }
    t.forecastDay=-1;t.state.seconds=200*86400u;
    assert(t.seasonalAxis(200)==8);
    auto same=t;same.state.seconds+=365*86400u;
    assert(same.seasonalAxis(200)==8);
    t.sampleIntent();auto copy=t;
    for(int n=0;n<60;++n)copy.sampleIntent();
    for(int i=0;i<8;++i)assert(t.intent[i].traits.ratings()==copy.intent[i].traits.ratings());
    std::swap(t.eco.genes[0],t.eco.genes[1]);t.sampleIntent();
    assert(t.intent[0].id==t.eco.genes[0].id && t.intent[0].traits.ratings()==t.response(0).ratings());
    t.care.oxygen=12;t.moveFish(.04f,{});
    for(auto a:t.activity)assert(a==Activity::Surface);
    std::printf("PASS %llu hunger levels, 10 species x 64 identities, cover, seasons, stress, priority and slot reuse\n",trials);
}

// Run a matched factorial design through the actual decision functions.
// A changed context never changes the random draw for a paired comparison.
static void neighbourhoods() {
    struct Counts {
        unsigned decisions=0,plays=0,guard=0,hide=0,school=0,energy=0,drive=0,curiosity=0;
        void add(const Disposition& p, Activity a, bool playsHere) {
            ++decisions;
            plays+=playsHere;
            guard+=a==Activity::Patrol || a==Activity::Chase;
            hide+=a==Activity::Hide;
            school+=a==Activity::School;
            energy+=p.energy;drive+=p.huntingDrive();curiosity+=p.curious;
        }
    };
    Counts weather[4],cover[2],stress[2],light[2],food[2],kind[speciesCount];
    constexpr int days[]={18,109,200,291};
    Tank empty;empty.setAuto(false);empty.fishGroup(3);
    for(int k=0;k<Garden::capacity;++k) empty.setRoot(k,Garden::empty,{});
    for(int k=0;k<8;++k) {
        auto& a=empty.state.stock[k];a=Tank::fry();a.growth=85;
        empty.eco.genes[k].shape=k;
        empty.motion[k]={float(54+18*k),117,1};
    }
    empty.eco.places[3]={198,199};
    auto garden=empty;
    for(int i=0;i<3;++i) {
        garden.setRoot(i,i,{uint8_t(78+30*i),198});
        garden.growth(i)=90;
    }
    // Five groups of eight rotate through ten species. Each appears in
    // four groups and gets the same 512 identity trials in every context.
    for(unsigned seed=0;seed<640;++seed) for(int date=0;date<4;++date) for(int flags=0;flags<16;++flags) {
        const int green=flags&1,alarm=(flags>>1)&1,bright=(flags>>2)&1,fed=(flags>>3)&1;
        Tank t=green?garden:empty;
        t.forecastDay=days[date];t.state.seconds=seed*571133u;t.illuminated=bright;
        for(int i=0;i<8;++i) {
            auto& g=t.eco.genes[i];g.shape=(i+2*(seed/128))%speciesCount;g.id=1+i+8*seed;g.temper=(seed+i)%4;g.home=(seed+i)%3;
            t.care.fish[i].stress=alarm?28:0;
            t.state.stock[i].fullness=fed?90:21;
        }
        t.sampleIntent();
        const int visit=t.playVisitor(t.state.seconds/7,true);
        assert(visit==t.playVisitor(t.state.seconds/7));
        for(int i=0;i<8;++i) {
            const auto& p=t.intent[i].traits;
            float x=0,y=0;
            t.steer(i,t.motion,x,y,p);
            for(auto* counts:{&weather[date],&cover[green],&stress[alarm],&light[bright],&food[fed],&kind[t.eco.genes[i].shape]})
                counts->add(p,t.activity[i],visit==i);
        }
    }
    assert(weather[2].energy>weather[0].energy && weather[1].curiosity>weather[3].curiosity);
    assert(light[1].energy>light[0].energy && stress[1].hide>stress[0].hide);
    assert(food[0].plays<food[1].plays && food[0].drive>food[1].drive);
    assert(cover[1].guard>cover[0].guard && kind[1].school>kind[5].school && kind[4].hide>kind[5].hide);
    for(auto& bin:kind)assert(bin.plays>0 && bin.decisions==32768);
    // Cover also physically blocks capture, independent of the hunter's drive.
    auto& t=garden;
    t.lagoon.shoal.age.fill(0);t.lagoon.shoal.age[0]=Shoal::adult;
    t.state.stock[0].fullness=10;
    assert(t.canHunt(0));
    for(int i=1;i<8;++i)t.state.stock[i].fullness=100;
    auto& group=t.lagoon.shoal;
    while(!group.seeksPrey(t.eco.genes[0].id,10,t.response(0).huntingDrive())) {
        ++group.clock;
        assert(group.clock<100000);
    }
    t.school[0].x=78;t.school[0].y=194;
    t.seekPrey();assert(t.leadHunter()<0);
    t.school[0].y=90;
    t.seekPrey();assert(t.leadHunter()==0);
    t.care.oxygen=12;t.moveFish(.04f,{});
    assert(t.leadHunter()<0 && t.activity[0]==Activity::Surface);
    std::printf("PASS 327680 decisions, shelter/open patrol+chase=%u/%u, stress/calm hide=%u/%u, hungry/fed play=%u/%u\n",
        cover[1].guard,cover[0].guard,stress[1].hide,stress[0].hide,food[0].plays,food[1].plays);
}

struct Viewer {
    std::string key="0",block;
    size_t full=0,wire=0,hits=0;
    void read(const Tank& t,const Live& live,bool drop=false) {
        char json[play::replyLimit];
        assert(play::describe(t,json,sizeof(json),&live));
        std::string plain=json;
        assert(play::describe(t,json,sizeof(json),&live,key.c_str()));
        if(drop)return;
        std::string response=json;
        wire+=response.size();full+=plain.size();
        auto stamp=response.rfind(",\"basis\":\"");
        assert(stamp!=response.npos);
        auto next=response.substr(stamp+10,16);
        assert(next.size()==16);
        response.resize(stamp);
        const std::string marker=",\"details\":{";
        const auto at=response.find(marker);
        if(at==response.npos) {
            assert(key==next && !block.empty());++hits;
        }else{
            assert(response.back()=='}');
            block=response.substr(at+marker.size(),response.size()-at-marker.size()-1);
            response.resize(at);
        }
        key=next;
        assert(response+","+block+"}"==plain);
    }
};
static void network() {
    Tank t;t.setAuto(false);t.fishGroup(3);
    for(auto& a:t.state.stock){a=Tank::fry();a.growth=83;a.fullness=43;}
    UI ui;NetworkView net;Climate c;SoundLog log;
    Live live{ui,net,c,log,0,-1,[](int){return true;}};
    Viewer a,b;
    for(int n=0;n<480;++n) {
        live.now+=180;
        for(int k=0;k<6;++k)t.advance(.03f,c);
        if(n%23==0)a.key="0";
        if(n%31==0)b.key="0";
        if(n==45)++net.play.session;
        if(n==96)t.addDirt(175,3);
        if(n==99)t.clean();
        if(n==101)t.mealFor(t.eco.genes[1].id);
        if(n==142)assert(std::string_view(play::apply(t,"draw,41,80808001ff01"))=="stored");
        if(n==154)t.splash();
        if(n==233)t.lagoon.garden.revision++;
        if(n==256)t.farewell.start(3,100,100,true);
        if(n==310)live.externalPose=10;
        if(n==360)live.externalPose=-1;
        a.read(t,live,n%37==0);
        if(n%3!=0)b.read(t,live,n%41==0);
    }
    assert(a.hits>200 && b.hits>115 && a.wire<a.full && b.wire<b.full);
    std::printf("PASS two independent viewers, drops and resync. full=%zu wire=%zu hits=%zu tank=%zu snapshot=%zu\n",
        a.full+b.full,a.wire+b.wire,a.hits+b.hits,sizeof(Tank),sizeof(Snapshot));
}
static void occupancy() {
    auto send=[](Tank& t,const char* command) {
        char suffix[12];std::snprintf(suffix,sizeof(suffix),"@%08x",unsigned(t.roster));
        assert(std::string_view(play::dispatch(t,std::string(command)+suffix))=="ok");
    };
    Tank t;
    t.setAuto(false);
    send(t,"refuge,0");
    for(int i=1;i<6;++i) t.state.stock[i].fullness=i==1?15:98;
    assert(t.feed());
    for(int frame=0;frame<600 && !t.motion[1].afterBite;++frame)t.advance(.04f,{});
    assert(t.motion[1].afterBite>0);
    const auto diner=t.eco.genes[1].id;
    const auto other=t.refuge[0].gene.id;
    send(t,"refuge,1");
    for(int frame=0;frame<2000;++frame)t.advance(.04f,{});
    assert(t.state.stock[1].life==Life::Empty);
    t.splash(123,120);
    send(t,"return,1");send(t,"return,0");
    assert(t.eco.genes[1].id==other && t.eco.genes[0].id==diner);
    for(int frame=0;frame<28;++frame) {
        t.advance(.04f,{});
        assert(t.motion[1].afterBite==0 && !t.flights[1].speed);
        assert(t.activity[1]!=Activity::Swallow && t.activity[1]!=Activity::Flee);
    }
    assert(t.history(other)->meals==0 && t.history(diner)->meals==1);
    std::puts("PASS no inherited mouth, alarm or meal after slot reuse");
}

static void breeding() {
    int draws[6]{},combinations[6][6]{};
    for(unsigned k=0;k<4096;++k) {
        Tank a;
        a.lagoon.shoal.seedOnce(k);
        a.state.seconds=2+11*k;
        for(int i=0;i<6;++i) {a.state.stock[i].growth=90;a.state.stock[i].fullness=72;}
        Tank b=a;
        std::reverse(b.eco.genes.begin(),b.eco.genes.begin()+6);
        a.second({});b.second({});
        const auto& x=a.eco.genes[6];const auto& y=b.eco.genes[6];
        assert(a.state.stock[6].life==Life::Egg && x.mother==y.mother && x.father==y.father);
        assert(x.mother>=1 && x.father>x.mother && x.father<=6);
        ++draws[x.mother-1];++draws[x.father-1];++combinations[x.mother-1][x.father-1];
    }
    for(int i=0;i<6;++i) {
        assert(draws[i]>950 && draws[i]<1800);
        for(int j=i+1;j<6;++j)assert(combinations[i][j]>100);
    }
    std::printf("PASS 4096 pairs invariant to seat order, all 15 pairs, counts=%d,%d,%d,%d,%d,%d\n",
        draws[0],draws[1],draws[2],draws[3],draws[4],draws[5]);

    Tank a,b;a.lagoon.shoal.seedOnce(83);b.lagoon.shoal.seedOnce(92);
    a.fishGroup(3);b.fishGroup(3);
    Tank replay=a;replay.roster=123;
    unsigned different=0;
    for(int n=0;n<3600;++n) {
        a.advance(.05f,{});b.advance(.05f,{});replay.advance(.05f,{});
        for(int i=0;i<6;++i) {
            assert(a.motion[i].x==replay.motion[i].x && a.motion[i].y==replay.motion[i].y && a.activity[i]==replay.activity[i]);
            different+=a.motion[i].x!=b.motion[i].x || a.motion[i].y!=b.motion[i].y || a.activity[i]!=b.activity[i];
        }
    }
    assert(different>10800);
    std::printf("PASS replay 21600 equal, other seeds different=%u\n",different);
    auto p=a.response(0);
    assert(Shoal::playOdds(p,99,0)>Shoal::playOdds(p,10,30));
    auto& shoal=a.lagoon.shoal;
    for(unsigned age:{11u,30u,31u,70u,71u}) {
        shoal.age[0]=age;
        unsigned weak=0,strong=0;
        for(shoal.clock=0;shoal.clock<10000;++shoal.clock) {
            weak+=shoal.slipsAway(0,2,-4);strong+=shoal.slipsAway(0,2,4);
        }
        if(age==71)assert(!strong && !weak);
        else assert(weak>0 && weak<strong && strong<10000);
    }
    std::puts("PASS dynamic play and juvenile escape, adult contact");
}

static void frames() {
    auto idle=ForecastActivity::sample();
    assert(!ForecastActivity::overlaps(idle,idle));
    {
        ForecastActivity fetch;
        auto active=ForecastActivity::sample();
        assert(ForecastActivity::overlaps(idle,active));
        assert(ForecastActivity::overlaps(active,active));
    }
    auto done=ForecastActivity::sample();
    assert(ForecastActivity::overlaps(idle,done));
    assert(!ForecastActivity::overlaps(done,done));
    FrameStats s;
    FrameTrace trace;
    trace.view=FrameTrace::Play;
    assert(!s.record(100,110,true,trace));
    assert(!s.record(140,160,false,trace));
    trace.view=FrameTrace::Other;
    trace.unchanged=true;
    assert(!s.record(310,324,true,trace));
    assert(s.play==1 && s.other==1 && s.unchanged==1);
    assert(s.frames==2 && s.failed==1 && s.work==20 && s.gap==214);
    assert(s.record(60100,60110,false));
    s.reset(60110);
    assert(!s.play && !s.other && !s.unchanged);
    assert(!s.record(60260,60267,true));
    assert(s.frames==1 && !s.failed && s.gap==60267-324);
    std::puts("PASS LCD failed transfer, recovery gap and report boundary");
}

int main(){contexts();neighbourhoods();network();occupancy();breeding();frames();}
