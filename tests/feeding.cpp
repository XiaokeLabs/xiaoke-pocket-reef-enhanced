// SPDX-License-Identifier: MIT
// Run the same unattended tank at the display cadence in both modes.
#include "tank.hpp"
#include <cassert>
#include <cstdio>
using namespace band;

struct Meals {
    unsigned jobs=0,portions=0,fine=0,health=100;
};

Meals week(int mode) {
    Tank t;
    assert(t.fishGroup(mode));
    const auto& s=t.lagoon.shoal;
    Meals r;
    unsigned native=0,cave=0,empty=0,longest=0,streak=0;
    unsigned swimmers=0,previous=0,minGap=7*86400,maxGap=0,watch=0,concurrent=0;
    Climate climate{};
    for(int second=0;second<7*86400;++second) {
        for(int i=0;i<32;++i) {
            const auto started=t.startedJobs;
            const bool crumbs=t.crumbs.active;
            const int eggs=s.eggs();
            t.advance(1.f/32,climate);
            if(t.startedJobs!=started && (t.job.action==Action::Feed || t.job.action==Action::Nursery)) {
                ++r.jobs;
                for(const auto& p:t.food) r.portions+=p.active;
            }
            if(!crumbs && t.crumbs.active) ++r.fine;
            if(s.eggs()>eggs) ++(s.nursery.supplied?cave:native);
        }
        swimmers+=s.fish();
        if(s.caught!=previous) {
            const unsigned gap=second+1-watch;
            if(previous) minGap=std::min(minGap,gap);
            maxGap=std::max(maxGap,gap);
            previous=s.caught;watch=second+1;
        }
        int hunters=0;
        unsigned claimed=0;
        for(const auto& h:t.hunts) if(h.active()) {
            assert(h.prey<12 && s.age[h.prey]>10 && !(claimed&(1u<<h.prey)));
            claimed|=1u<<h.prey;++hunters;
        }
        if(hunters>1) ++concurrent;
        for(const auto& f:t.state.stock) if(f.life==Life::Fish) r.health=std::min(r.health,unsigned(f.health));
        assert(s.admitted+s.hatched==s.caught+s.fish() && s.occupied()<=12);
        if(!s.fish()) {++empty;++streak;longest=std::max(longest,streak);}
        else streak=0;
    }
    assert(t.count(Life::Fish)==8 && r.health>=95 && s.admitted==8 && native);
    if(mode==3) {
        assert(cave && s.caught && s.escaped && concurrent);
        // Check the average of this scenario, never enforce a time window
        // on an individual hunt. Long gaps and immediate follow-ups are valid.
        const double minutes=7.*1440/s.caught;
        assert(minutes>7 && minutes<14 && minGap<60 && maxGap>1200);
        std::printf("PASS natural mean=%.2f min gaps=%u..%u s concurrent=%u s mean-school=%.2f\n",
                    minutes,minGap,maxGap,concurrent,swimmers/(7.*86400));
        // A catch can land just before midnight on day seven. Follow any
        // pending clutch to hatch without adding to the week's feed totals.
        constexpr unsigned maxEmpty=(Shoal::broodMinutes+10)*60;
        assert(longest<=maxEmpty);
        if(streak) {
            auto follow=t;
            const auto& group=follow.lagoon.shoal;
            unsigned seconds=0;
            while(!group.fish() && seconds+streak<maxEmpty) {
                assert(group.eggs() || group.nursery.wait);
                for(int i=0;i<32;++i) follow.advance(1.f/32,climate);
                ++seconds;
            }
            assert(group.fish() && group.hatched>s.hatched);
            assert(group.admitted+group.hatched==group.caught+group.fish());
            std::printf("PASS final empty spell %u s + %u s to hatch %u fry\n",
                        streak,seconds,group.hatched-s.hatched);
        }
    } else assert(!cave && !s.caught);
    std::printf("mode=%d feeds=%u portions=%u eaten=%u fine=%u low-health=%u captures=%u native=%u cave=%u empty-s=%u longest-s=%u\n",
                mode,r.jobs,r.portions,t.eco.meals,r.fine,r.health,s.caught,native,cave,empty,longest);
    return r;
}

// Exercise the maximum demand on the cave. Consume every brood right after
// hatching, alternate manual release and recovery, and reboot during refill.
void nurseryDecade() {
    Tank t;t.setAuto(false);t.fishGroup(1);
    auto& s=t.lagoon.shoal;
    unsigned manual=0,recovery=0;
    constexpr unsigned cycles=10u*365*24*60/Shoal::broodMinutes;
    for(unsigned n=0;n<cycles;++n) {
        if(n%2==0) {
            assert(!s.nursery.wait && t.placeEggs());++manual;
        } else {
            assert(s.eggs()==4 && s.nursery.wait==Shoal::broodMinutes);++recovery;
        }
        assert(!t.placeEggs());
        for(int k=0;k<12;++k) if(s.age[k]>10)s.capture(k,1);
        for(int minute=1;minute<=Shoal::broodMinutes;++minute) {
            t.care.oxygen=96;t.care.water10=250;t.care.dissolved=0;t.care.level=98;t.clean();
            t.state.seconds+=60;t.minuteGarden({});
            if(minute==10) {
                assert(s.fish()==4 && !s.eggs() && !s.nursery.supplied);
                t.moveSchool(.02f);
                for(int k=0;k<12;++k) if(s.age[k]>10) {
                    assert(t.insideCave(t.school[k].x,t.school[k].y));
                    s.capture(k,1);t.school[k]={};
                }
            }
            if(minute==12 && n%32==0) {
                const Snapshot copy=t;t=Tank{};static_cast<Snapshot&>(t)=copy;
            }
            if(minute==15)t.fishGroup(n%2?1:3);
            if(minute>=10 && minute<Shoal::broodMinutes)assert(!s.occupied() && s.nursery.wait==Shoal::broodMinutes-minute && !t.placeEggs());
        }
        assert(s.hatched==4*(n+1) && s.caught==s.hatched+8 && s.admitted==8);
    }
    std::printf("PASS decade minutes=%u manual=%u recovery=%u hatched=%u\n",t.state.seconds/60,manual,recovery,s.hatched);
}
int main() {
    std::setbuf(stdout,nullptr);
    nurseryDecade();
    const auto calm=week(1),hunt=week(3);
    assert(hunt.jobs<calm.jobs && hunt.portions<calm.portions && hunt.jobs+hunt.fine<calm.jobs+calm.fine);
}
