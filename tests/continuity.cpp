// SPDX-License-Identifier: MIT
// Keep the random stream fixed between paired layouts and meal schedules.
// Report distributions without making a particular catch interval a rule.
#include "tank.hpp"
#include <cassert>
#include <cstdio>
#include <vector>

using namespace band;
struct Sample {
    uint32_t captures=0,empty=0,longest=0,extras=0,minOxygen=100,lowHealth=100;
    std::vector<uint32_t> gaps;
};
static void clearRoots(Tank& t) {
    for(int i=0;i<Garden::capacity;++i)
        if(t.planted(i))assert(std::string_view(t.gardenEdit(2,i,{}))=="ok");
    assert(t.thickest()<0);
}
static void run(unsigned seed,int scene,bool extra,Sample& results) {
    Tank t;
    t.lagoon.shoal.seedOnce(seed);
    if(scene==0)clearRoots(t);
    if(scene==2) {
        assert(std::string_view(t.gardenEdit(0,4,{87,199}))=="ok");
        assert(std::string_view(t.gardenEdit(0,3,{178,199}))=="ok");
    }
    assert(t.fishGroup(3));
    Climate c;
    uint32_t last=0,streak=0;
    auto& s=t.lagoon.shoal;
    for(uint32_t second=1;second<=86400;++second) {
        if(extra && second%1200==0 && t.feed())++results.extras;
        const auto before=s.caught;
        while(t.state.seconds<second) {
            const bool contact=t.job.action!=Action::Idle ||
                std::any_of(t.food.begin(),t.food.end(),[](const auto& p){return p.active;});
            t.advance(t.leadHunter()>=0?.0625f:contact?.25f:1.f,c);
        }
        if(s.caught!=before) {
            if(last) results.gaps.push_back(second-last);
            last=second;
        }
        results.minOxygen=std::min(results.minOxygen,unsigned(t.care.oxygen));
        assert(s.occupied()<=12 && s.admitted+s.hatched==s.caught+unsigned(s.fish()));
        if(!s.fish()) {
            ++results.empty;
            results.longest=std::max(results.longest,++streak);
            assert(s.eggs() || s.nursery.wait);
        } else streak=0;
        if(second%60==0) for(const auto& a:t.state.stock)
            if(a.life==Life::Fish) results.lowHealth=std::min(results.lowHealth,unsigned(a.health));
    }
    assert(s.caught>0 && s.hatched>0 && t.count(Life::Fish)>=6);
    if(scene==0) assert(t.thickest()<0);
    results.captures+=s.caught;
}
int main() {
    for(int scene:{0,1,2}) for(bool supplement:{false,true}) {
        Sample r;
        for(int seed=1;seed<=8;++seed)run(17*seed,scene,supplement,r);
        std::sort(r.gaps.begin(),r.gaps.end());
        assert(!r.gaps.empty() && r.lowHealth>=85 && r.minOxygen>=30);
        assert((r.extras>0)==supplement);
        std::printf("scene=%d extras=%u caught=%u mean-s=%.1f gap-p50=%u gap-p95=%u empty=%u longest=%u min-health=%u min-oxygen=%u\n",
             scene,r.extras,r.captures,8.*86400/r.captures,r.gaps[r.gaps.size()/2],r.gaps[95*r.gaps.size()/100],
             r.empty,r.longest,r.lowHealth,r.minOxygen);
        std::fflush(stdout);
    }
    for(int day=0;day<3650;++day) {
        // A separate daily intervention, holding the climate and starting
        // tank constant. Cover both halves of the day and all seasons.
        Tank t;t.lagoon.shoal.seedOnce(day+1);
        t.state.seconds=86400u*day+(day%2?52000:5000);
        Climate c;clearRoots(t);
        t.journal.replant=1;
        for(int s=0;s<480;++s)t.advance(1,c);
        if(day%2) {
            assert(t.thickest()<0);
            c.weather.sky=Sky::Clear;c.weather.day=true;
            for(int s=0;s<480;++s)t.advance(1,c);
        }
        assert(t.thickest()>=0 && t.care.oxygen>=40);
    }
    std::puts("PASS 48 seeded tank days, three layouts and two feeding patterns, 3650 replant checks");
}
