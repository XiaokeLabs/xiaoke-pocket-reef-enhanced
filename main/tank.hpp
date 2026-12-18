// SPDX-License-Identifier: MIT
#pragma once
#include "water.hpp"
#include "garden.hpp"
#include "mouth_profiles.hpp"
#include "cleaning.hpp"
#include "floating_text.hpp"
#include "prism_view.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace band {
enum class Life : uint8_t { Empty, Egg, Fish };
enum class Toy : uint8_t { Ball, Ring, Float };
enum class Sky : uint8_t { Unknown, Clear, Cloud, Rain, Snow, Fog, Storm };
struct Weather {
    Sky sky = Sky::Unknown;
    int temperature10 = 0;
    bool day = true;
    Wind wind{};
    int yearDay=-1; // 0-based day from the forecast, or use the saved aquarium clock.
};
struct Sensors {
    int lux = -1;
    int temperature10 = -10000;
    int cameraLevel = -1; // uncalibrated relative brightness, 0..100
    int lightBias = 0; // right minus left brightness, -100..100
};
struct Climate {
    Weather weather{};
    Sensors sensors{};
    int lamp = 0; // 0 auto, 1 on, 2 off. The real light sensor takes precedence.
    bool hasTemperature() const { return sensors.temperature10 != -10000 || weather.sky != Sky::Unknown; }
    int temperature() const { return sensors.temperature10 != -10000 ? sensors.temperature10 : weather.temperature10; }
    bool lit() const {
        if (sensors.lux >= 0) return sensors.lux >= 200;
        if (sensors.cameraLevel >= 0) return sensors.cameraLevel >= 25;
        if (lamp) return lamp == 1;
        return weather.sky == Sky::Unknown || weather.day;
    }
};
struct Animal {
    Life life = Life::Empty;
    uint8_t fullness = 0, growth = 0, health = 100;
    uint16_t eggSeconds = 0, digestion = 0;
};
struct Save {
    uint32_t magic = 0x52424631;
    uint32_t seconds = 0;
    std::array<Animal,8> stock{};
    uint16_t breedingWait = 0;
    uint8_t waste = 0, toy = 0, lamp = 0, city = 0;
    // This was the two-byte tail padding of Save. Only recognize an
    // explicit opt-out, so old selections 0..2 remain ordinary toys.
    static constexpr uint16_t toyOff=0x544f;
    uint16_t toySetting=0;
};
static_assert(sizeof(Save)==80);
inline bool valid(const Save& s, int cities) {
    if (s.magic != Save{}.magic || s.city >= cities || s.toy > 2 || s.lamp > 2 || s.waste > 100) return false;
    for (const auto& a : s.stock)
        if (a.life > Life::Fish || a.growth > 100 || a.fullness > 100 || a.health > 100 ||
            (a.life==Life::Fish && a.health==0)) return false;
    return true;
}
struct Snout;
struct Swimmer {
    static constexpr float leftWall=24.f,rightWall=216.f;
    float x=0,y=0,direction=1;
    float turn=direction,pitch=0,finPhase=0;
    float lagX=0,lagY=0,visualVX=0,visualVY=0,finRate=3;
    // Transient locomotion only. No per-frame state is written to the save.
    float vx=0,vy=0,yaw=direction,reverseTime=0,afterBite=0;
    int companion=-1;
    float runout=0;
    // Adapted from Aquarium Espresso's ACT_HOLD and effort response.
    // Copyright (c) 2026 mochimochi-man, see licenses/AQUARIUM-ESPRESSO-MIT.txt.
    // Positive time cruises, negative time hovers. Never queue a deferred
    // reversal or a dive while handling a meal, a startle or low oxygen.
    float cruiseTime=0,drive=1,holdY=0;
    // Camera distance lives only on the moving fish. The near plane keeps
    // the full native growth tier, including the dimensions of custom art.
    float z=0;
    float projection() const {return 1.f-.21f*z;}
    static float course(unsigned id,float time) {
        // Integer cycles per Tank::animationPeriod so rollover is invisible.
        return .5f-.5f*std::cos((.165f+.015f*(id%5))*time+2.4f*((id+28)%29));
    }
    void approachDepth(float target,float dt) {
        const float step=std::min(.16f*dt,std::abs(target-z)*dt/(.75f+dt));
        z+=std::clamp(target-z,-step,step);
    }
    void cruise(float dt,unsigned id,bool free,float& tx,float& ty,int energy=50) {
        const float interval=(3.6f+.52f*(id%8))*(.64f+.0072f*energy);
        if(!free || turn*direction<.98f || x<47 || x>193 || runout>0) {
            cruiseTime=interval;drive=1;
            return;
        }
        if(cruiseTime==0) cruiseTime=interval;
        if(cruiseTime>0) {
            cruiseTime-=dt;
            if(cruiseTime<=0) {
                holdY=y;
                cruiseTime=-(1.7f+.32f*(id%7))*(1.50f-.01f*energy);
            }
        } else {
            cruiseTime+=dt;
            if(cruiseTime>=0) cruiseTime=interval;
        }
        const bool hover=cruiseTime<0;
        if(hover) {
            tx=x+direction*22;
            ty=holdY;
        }
        const float want=hover?.05f:1.f;
        drive+=(want-drive)*std::min(1.f,dt*(want>drive?6.f:1.6f));
    }
    // Effort is carried in finRate, already sampled by the LAN viewer.
    static float finEffort(float stroke) {
        return stroke/std::sqrt(1.f+stroke*stroke);
    }
    float effort() const {return finEffort(std::max(0.f,finRate-2.45f)*.13f);}
    float widthScale() const {return std::sqrt(.16f+.84f*turn*turn);}
    float curl() const {return 1-turn*turn;}
    Snout inkPoint(float dx,float dy,float half) const;
    float inkPitch() const {return pitch*turn*turn+.36f*curl();}
    void face(float sign) {
        direction=sign;
        reverseTime=-.68f;
        runout=16.f;
    }
    // Derive velocity from a stroke and the distance left to swim. A long
    // crossing adds effort, a short one brakes smoothly into the waypoint.
    // One vector keeps a diagonal stroke as strong as a horizontal one.
    static float steering(float dx,float dy,float pace,float coast) {
        // Brake by distance. Multiplying the coast radius by pace would
        // flatten a stronger stroke into the same velocity near the target.
        const float d2=dx*dx+dy*dy;
        return pace>0 ? std::sqrt((1+d2/(200.f*200.f))/(d2+coast*coast))*pace : 0;
    }
    void swim(float dt,float dx,float dy,float pace,float surface,bool urgent,float thrust=1.f,const Scenery* cave=nullptr,bool manta=false) {
        // Wait for a persistent change of course. Finish the turn even if
        // a neighbour's nose, or a drifting pellet, crosses our centre.
        // Finish the outward leg before reacting to a moving companion again.
        // Food and evasive manoeuvres may override that course.
        if(!urgent) {
            const float behind=direction>0?x-leftWall:rightWall-x;
            if(dx*direction<0 && (runout>0 || behind<10))
                dx=direction*(std::abs(dx)>14.f?10.f:0.f);
        }
        dx=std::clamp(dx,leftWall-x,rightWall-x);
        const float wake=urgent?1.5f:6.f;
        if(reverseTime<0) reverseTime=std::min(0.f,reverseTime+dt);
        // A knock can trigger an immediate dive, but cannot interrupt a
        // half-finished turn. A new target must still be there on exit.
        if(dx*direction < -wake && (!manta || yaw*direction>.97f)) {
            if(reverseTime>=0) {
                reverseTime+=dt;
                if(reverseTime>=(urgent?.055f:.18f)) face(-direction);
            }
        } else if(reverseTime>0) reverseTime=0;
        // Linger briefly in the curved part of the turn, then let the tail unwind.
        // A cruising ray banks through a thin side profile. Retain the
        // immediate response to a knock, a hunt or a low oxygen alarm.
        const float step=dt/(urgent?.21f:manta?1.43f:.53f)*(.85f+.30f*yaw*yaw);
        yaw+=std::clamp(direction-yaw,-step,step);
        // A slow bank may still be crossing the front view when a
        // faster stimulus arrives. Lock the exit from the actual crossing.
        if((turn<0)!=(yaw<0)) reverseTime=std::min(reverseTime,-.51f);
        turn=yaw*(1.5f-.5f*yaw*yaw);
        // Brake before the nose swings round, then accelerate on the exit.
        const float front=std::max(0.f,direction*turn);
        // Only the small school can pass the arch. Start rising before
        // reaching the rock, including during a fast chase or a turn.
        if(cave) {
            const float distance=std::abs(x+vx*.34f-cave->x);
            if(distance<48) dy=std::min(dy,cave->y-23.f-y+std::max(0.f,distance-27)*2.6f);
        }
        const float along=std::max(0.f,dx*direction)*front;
        const float pull=steering(along,dy,pace,urgent?8.f:6.f);
        const float forward=along*pull;
        // The shoulder leads a slow turn away from the nearest boundary.
        const float bank=urgent?0.f:(y<116.f?1.f:-1.f)*curl()*.62f*pace;
        const float rise=dy*pull+bank*(manta?.42f:1.f);
        const float response=dt/(dt+(urgent?.085f:.145f));
        vx+=(forward*direction-vx)*response;
        vy+=(rise-vy)*response;
        float nextX=std::clamp(x+vx*dt,leftWall,rightWall);
        float nextY=std::clamp(y+vy*dt,surface,201.f);
        if(cave && std::abs(nextX-cave->x)<24 && nextY>cave->y-19) {
            // Slide around the lip. Do not teleport a swimmer if the user
            // has just placed a rock under it.
            if(std::abs(x-cave->x)>=24) nextX=cave->x+(x<cave->x?-24:24);
            else nextY=std::min(nextY,std::max(y,cave->y-19.f));
        }
        animate(dt,nextX-x,nextY-y,pace,thrust,manta);
        runout=std::max(0.f,runout-std::max(0.f,(nextX-x)*direction));
        x=nextX;y=nextY;
        const float edge=urgent?.3f:std::clamp(std::abs(vx)*.12f,.3f,2.2f);
        if((x<=leftWall+edge && direction<0) || (x>=rightWall-edge && direction>0)) {
            if(urgent) vx=0;
            face(-direction);
        }
    }
    float visualX() const {return x+lagX;}
    float visualY() const {return y+lagY;}
    void animate(float dt,float dx,float dy,float speed,float thrust=1.f,bool manta=false) {
        // Ease the rendered position through a change of course. The tank
        // still uses x and y for feeding, collisions and other interactions.
        const float response=1.f/(.075f+dt);
        visualVX=(dx-lagX)*response;
        visualVY=(dy-lagY)*response;
        lagX=-visualVX*.075f;lagY=-visualVY*.075f;
        // Pitch follows the actual climb. A small counterstroke on the
        // return beat runs through the shoulder even while hovering.
        const float trim=.022f*std::sin(finPhase-.65f)*turn*turn;
        const float target=std::clamp(.245f*visualVY/std::max(3.f,speed)+trim,-.26f,.26f);
        pitch+=(target-pitch)*dt/(.12f+dt);
        const float travel=std::abs(visualVX)+.72f*std::abs(visualVY);
        const float work=travel*thrust;
        // A ray glides through the recovery stroke. Its wings follow
        // the water speed, not the alternating effort of a tail beat.
        const float rate=manta ? 2.82f+.019f*travel :
            2.45f+.22f*work/std::sqrt(1+.014f*work)+3.55f*curl();
        finRate+=(rate-finRate)*dt/(.095f+dt);
        finPhase+=finRate*dt;
        constexpr float cycle=6.2831853f;
        if(finPhase>=cycle) finPhase-=cycle*std::floor(finPhase/cycle);
    }
};
// The same curved spine as the fish artwork. Keep contact, lips and the
// visible end of a swallowed minnow together through banking and pitch.
struct Snout {
    float dx,dy;
    static float width(int growth,int kind) {
        static_assert(std::size(growthWidths)==speciesCount && std::size(mouthProfiles)==speciesCount);
        return growthWidths[kind][std::clamp(growth/25,0,3)];
    }
    static Snout at(const Swimmer& m,float width,int kind) {
        const float side=m.direction*m.turn,flex=std::max(0.f,1-side*side);
        const float front=std::sqrt(flex),k=.055f*flex,scale=width*m.projection()/54.f;
        const auto& mouth=mouthProfiles[kind];
        if(kind==mantaKind || kind==jellyKind) {
            const float dx=scale*m.turn*mouth.reach;
            return {dx,scale*mouth.height+dx*m.pitch*m.turn*(kind==jellyKind?.24f:1.f)};
        }
        const float nose=mouth.reach;
        const float along=k>.0001f?std::sin(k*nose)/k:nose;
        const float bow=k>.0001f?(1-std::cos(k*nose))/k-3.1f*flex:0;
        const float dx=m.direction*scale*(side*along+front*bow);
        const float level=mouth.height*std::sqrt(1-.2025f*flex*flex);
        return {dx,dx*m.pitch*m.turn+scale*(level+.45f*flex*(front*along-side*bow))};
    }
};
inline Snout Swimmer::inkPoint(float dx,float dy,float half) const {
    const float s=dx/half,flex=curl(),tail=.5f-.5f*s;
    const float wave=(.53f+.47f*effort())*(.2f+2.1f*tail*tail)*std::sin(finPhase-tail*3.5f);
    return {projection()*(dx*turn*(1-.22f*s*s*flex)+direction*half*flex*(.54f*s*s-.17f)),
            projection()*(dy*(1-.12f*flex)+dx*inkPitch()+wave)};
}
struct Pellet {
    float x=0, y=0;
    bool active=false;
    int target=-1, eater=-1;
    float pull=0;
    void release() { eater=-1;pull=0; }
    float blend() const {return pull*pull*(3-2*pull);}
};
struct SnapshotV2 {
    Save state{};
    Habitat care{};
    // When all eight seats are occupied, a guest can trade places with a resident.
    std::array<Animal,4> reserve{},guests{};
    std::array<Resident,4> reserveInfo{};
    bool sane(int cities,const Album& album) const {
        if(!valid(state,cities) || !care.valid() || !album.valid()) return false;
        Save holder;
        for(int i=0;i<4;++i) {
            holder.stock[i]=reserve[i];holder.stock[i+4]=guests[i];
            if(reserveInfo[i].design || reserveInfo[i].lineage>8) return false;
        }
        for(auto f:care.fish) if(f.design && !album.drawings[f.design-1].size) return false;
        return valid(holder,cities);
    }
};
struct RefugeFish { Animal fish{}; Resident resident{}; Gene gene{}; };
inline constexpr size_t refugeCapacity=4;
template<class Ecology,size_t Capacity=2>
struct SnapshotWithEcology : SnapshotV2 {
    Ecology eco{};
    std::array<RefugeFish,Capacity> refuge{};
    bool sane(int cities,const Album& album) const {
        if(!SnapshotV2::sane(cities,album) || !eco.valid()) return false;
        return validRefuge(refuge,cities,album);
    }
    template<size_t N>
    static bool validRefuge(const std::array<RefugeFish,N>& entries,int cities,const Album& album) {
        Save check;
        for(unsigned i=0;i<entries.size();++i) {
            const auto& v=entries[i];check.stock[i]=v.fish;
            if(v.resident.stress>100 || v.resident.settling>300 || !v.gene.valid() || v.resident.design>album.drawings.size() || v.resident.lineage>8 || v.fish.life==Life::Egg)
                return false;
            if(v.resident.design && (v.fish.life!=Life::Fish || !album.drawings[v.resident.design-1].size)) return false;
        }
        return valid(check,cities);
    }
    void adoptLegacy(const SnapshotV2& previous) {
        static_cast<SnapshotV2&>(*this)=previous;
        eco=Ecology{};refuge={};
        eco.places[1].x=care.gardenX;
        for(int z=0;z<3;++z) eco.plants[z].sync(care.bed[z].film);
        for(int i=0;i<8;++i) {
            int shape=care.fish[i].lineage?care.fish[i].lineage-1:i;
            eco.genes[i]={uint16_t(i+1),0,0,uint8_t(shape),uint8_t(shape),0,uint8_t(i%4),1,uint8_t(i%3)};
            if(shape<8 && state.stock[i].life==Life::Fish && !care.fish[i].design) eco.seen|=1<<shape;
        }
        if(care.found>=3) eco.award(0);
        for(int i=0;i<4;++i) if(reserve[i].life==Life::Fish) {
            int shape=reserveInfo[i].lineage?reserveInfo[i].lineage-1:i;
            eco.held[i]={eco.nextId(),0,0,uint8_t(shape),uint8_t(shape)};
        }
    }
};
using SnapshotV3=SnapshotWithEcology<LegacyEcosystem>;
template<class Ecology,size_t Capacity=2>
struct SnapshotWithDeposits : SnapshotWithEcology<Ecology,Capacity> {
    Deposits deposits{};
    void restorePositions() {
        deposits={};
        for(int z=0;z<3;++z) this->eco.plants[z].sync(this->care.bed[z].film);
        deposits.sync(this->care,this->eco);
    }
    bool sane(int cities,const Album& album) const {
        return SnapshotWithEcology<Ecology,Capacity>::sane(cities,album) && deposits.valid(this->care,this->eco);
    }
};
using SnapshotV4=SnapshotWithDeposits<LegacyEcosystem>;
// The old two-seat layout remains the on-flash prefix through version nine.
struct SnapshotV5 : SnapshotWithDeposits<Ecosystem> {
    uint32_t shells=0;
};
struct Snapshot : SnapshotWithDeposits<Ecosystem,refugeCapacity> {
    Lagoon lagoon{};
    void storePrefix(SnapshotV5& dest) const {
        static_cast<SnapshotV2&>(dest)=*this;
        dest.eco=eco;dest.deposits=deposits;dest.shells=shells;
        std::copy_n(refuge.begin(),dest.refuge.size(),dest.refuge.begin());
    }
    void adoptLegacy(const SnapshotV5& old) {
        static_cast<SnapshotV2&>(*this)=old;
        eco=old.eco;deposits=old.deposits;shells=old.shells;
        importRefuge(old.refuge);
    }
    uint32_t shells=0;
    uint32_t foundShells() const {return std::max<uint32_t>(shells,care.found);}
    void adoptLegacy(const SnapshotV2& old) {
        SnapshotWithEcology<Ecosystem,refugeCapacity>::adoptLegacy(old);
        shells=old.care.found;
        restorePositions();
    }
    void adoptLegacy(const SnapshotV3& old) {
        importEcology(old);
        restorePositions();
    }
    void adoptLegacy(const SnapshotV4& old) {
        importEcology(old);
        deposits=old.deposits;
    }
private:
    void importRefuge(const std::array<RefugeFish,2>& old) {
        refuge={};
        std::copy(old.begin(),old.end(),refuge.begin());
    }
    void importEcology(const SnapshotV3& old) {
        static_cast<SnapshotV2&>(*this)=old;
        eco.import(old.eco);
        importRefuge(old.refuge);
        shells=old.care.found;
    }
public:
    bool sane(int cities,const Album& album) const {
        return SnapshotWithDeposits<Ecosystem,refugeCapacity>::sane(cities,album) && lagoon.valid();
    }
};
static_assert(sizeof(SnapshotV4)==1020 && sizeof(SnapshotV5)<1152 && sizeof(Snapshot)<=1280 && sizeof(Album)<1536);

// Bounded lifetime summaries follow individual IDs through all three homes.
// No frame history or append-only files on the six-sector NVS partition.
struct JournalV8 {
    struct LifeLog {
        uint32_t meals=0;
        uint16_t id=0,firstDay=0,adultDay=0,lastMeal=0,lastRest=0,offspring=0;
    };
    std::array<LifeLog,14> lives{};
    std::array<Resident,4> guests{};
    PrismView views[2]={{PrismView::Reflected,12,0,0},{PrismView::Reflected,0,0,0}};
    uint8_t profile=0,task=0,replant=0,groupLog=0;
    std::array<uint16_t,8> subjects{};
    bool valid() const {
        for(auto r:guests) if(r.stress>100 || r.lineage>8 || r.design>4 || r.settling>300) return false;
        return views[0].valid() && views[1].valid() && profile<2 && task<16 && replant<2;
    }
};
// One fixed-size timeline per identity. Day zero means the event was
// never observed, including milestones before an older save was imported.
struct JournalV9 : JournalV8 {
    struct Milestones {
        uint16_t firstMeal=0,growth25=0,growth50=0,growth75=0,fullSize=0;
        uint16_t firstChild=0,firstRest=0,returned=0,visits=0,rests=0;
    };
    std::array<Milestones,14> timeline{};
};
struct Journal : JournalV9 {
    // Append instead of moving any legacy diary or prism profile.
    static constexpr size_t overflow=refugeCapacity-2;
    std::array<LifeLog,overflow> extraLives{};
    std::array<Milestones,overflow> extraTimeline{};
    void clearExtra() {extraLives={};extraTimeline={};}
    static constexpr size_t count=8+4+refugeCapacity;
    const LifeLog& entry(size_t i) const {
        return i<lives.size()?lives[i]:extraLives[i-lives.size()];
    }
    LifeLog& entry(size_t i) {return i<lives.size()?lives[i]:extraLives[i-lives.size()];}
    const Milestones& dates(const LifeLog& log) const {
        for(size_t i=0;i<overflow;++i) if(&log==&extraLives[i]) return extraTimeline[i];
        return timeline[&log-lives.data()];
    }
    Milestones& dates(const LifeLog& log) {
        return const_cast<Milestones&>(static_cast<const Journal&>(*this).dates(log));
    }
};
struct Tank : Snapshot {
    Journal journal{};
    uint16_t today() const {return 1+state.seconds/86400;}
    const Journal::LifeLog* history(uint16_t id) const {
        if(id) for(size_t i=0;i<Journal::count;++i) if(journal.entry(i).id==id) return &journal.entry(i);
        return nullptr;
    }
    Journal::LifeLog& diary(uint16_t id) {
        if(id) for(size_t i=0;i<Journal::count;++i) if(journal.entry(i).id==id) return journal.entry(i);
        const auto exists=[&](uint16_t n) {
            for(int i=0;i<8;++i) if(state.stock[i].life!=Life::Empty && eco.genes[i].id==n) return true;
            for(auto& g:eco.held) if(g.id==n) return true;
            for(auto& g:eco.visitors) if(g.id==n) return true;
            for(auto& v:refuge) if(v.gene.id==n) return true;
            return false;
        };
        // Prefer unused entries. Recycle only retired IDs, including when
        // all eight residents, four designs and four resting fish coexist.
        size_t k=0;
        while(k<Journal::count && journal.entry(k).id) ++k;
        if(k==Journal::count) {
            k=0;while(k+1<Journal::count && exists(journal.entry(k).id)) ++k;
        }
        auto& slot=journal.entry(k);
        journal.dates(slot)={};
        slot={};slot.id=id;slot.firstDay=today();
        return slot;
    }
    void mealFor(uint16_t id) {
        auto& entry=diary(id);
        if(!entry.meals) journal.dates(entry).firstMeal=today();
        entry.lastMeal=today();Ecosystem::increment(entry.meals);
    }
    void restFor(uint16_t id) {
        auto& entry=diary(id);
        auto& dates=journal.dates(entry);
        if(!entry.lastRest) dates.firstRest=today();
        entry.lastRest=today();
        if(dates.rests<65535) ++dates.rests;
    }
    void returnedHome(uint16_t id) {
        if(!id) return;
        auto& dates=journal.dates(diary(id));
        dates.returned=today();
        if(dates.visits<65535) ++dates.visits;
    }
    void beginJournal() {
        for(int i=0;i<8;++i)
            if(state.stock[i].life==Life::Fish && eco.genes[i].id) diary(eco.genes[i].id);
        for(const auto& r:refuge) if(r.fish.life==Life::Fish && r.gene.id) diary(r.gene.id);
        for(const auto& g:eco.held) if(g.id) diary(g.id);
        for(const auto& g:eco.visitors) if(g.id) diary(g.id);
    }
    void rememberView(PrismView view) {
        if(view.mode!=PrismView::Off) journal.views[journal.profile]=view;
    }
     // A command captured in an older frame must never operate on a reused slot.
     uint32_t roster=1;
     uint16_t settlingId=0,dinerId=0;
    uint8_t eatenBefore=0,eatenAfter=0,eatenSlot=0;
     uint8_t saveStatus=0;
     uint32_t savedAt=0;
     void vacate(int slot) {
         for(auto& p:food) if(p.active) {
             if(p.target==slot) p.target=-1;
             if(p.eater==slot) p.release();
         }
         if(job.action==Action::Settle && job.zone==slot) {
             job={};++completedJobs;settlingId=0;cue=Action::Idle;cueCount=0;
         }
         if(hunts[slot].active()) stopHunt(slot);
         // The position belongs to the slot. An action belongs to its former fish.
         auto& m=motion[slot];
         m={m.x,m.y,m.direction};
         m.z=Swimmer::course(eco.genes[slot].id,state.seconds);
         for(auto& other:motion) if(other.companion==slot) other.companion=-1;
         flights[slot]={};activity[slot]=Activity::Swim;intent[slot]={};
     }
    std::array<Activity,8> activity{};
    bool daylight=true,illuminated=true;
    // All decorative sine frequencies divide this period. Rebase the visual
    // clock before float precision can swallow a normal display frame.
    static constexpr float animationPeriod=1256.6370614f;
    float lightLevel=1,jobElapsed=0;
    CleaningPass pass{};
    uint8_t remainingZones=0;
    bool frameStep=false;
    Job deferred{},pausedExchange{};
    float pausedElapsed=0;
    uint8_t deferredZones=0;
    uint32_t deferredGarden=0;
    uint16_t deferredFish=0;
    Deposits pendingTargets{};
    int deferredCut=-1;
    Scenery deferredPlace{};
    bool musicPaused=false;
    void record(Action action,int before,int after,int zone=0,bool group=false,uint16_t subject=0) {
        journal.subjects[care.cursor]=subject;
        journal.groupLog=(journal.groupLog&~(1u<<care.cursor))|(unsigned(group)<<care.cursor);
        care.log[care.cursor]={state.seconds,action,uint8_t(zone),uint8_t(before),uint8_t(after)};
        care.cursor=(care.cursor+1)%care.log.size();
    }
    static void intersect(Deposits& targets,const Deposits& current) {
        for(int i=0;i<240;++i) targets.bottom[i]=std::min(targets.bottom[i],current.bottom[i]);
        for(int i=0;i<48;++i) targets.leaves[i]=std::min(targets.leaves[i],current.leaves[i]);
        for(int i=0;i<36;++i) targets.glass[i]&=current.glass[i];
    }
    uint8_t waiting[3]{},waitingCount=0;
    float jobAge() const {
        return CleaningPass::handles(job.action)?float(pass.tick)/CleaningPass::rate:jobElapsed;
    }
    bool enqueue(int track) {
        if(track<0 || track>=3) return false;
        if(!showTicks) {song=track;showTicks=12;}
        else if(!queued) queued=track+1;
        else if(waitingCount<3) waiting[waitingCount++]=track+1;
        else return false;
        return true;
    }
    Album album{};
    TextCollection floatingText{};
    bool textDirty=false;
    Job job{};
    uint32_t startedJobs=0,completedJobs=0;
    Action cue=Action::Idle;
    std::array<Action,4> cues{};
    uint8_t cueCount=0;
    void signal(Action sound) {
        if(cue!=Action::Idle && cueCount<cues.size()) cues[cueCount++]=cue;
        cue=sound;
    }
    Action nextCue() {
        const auto head=cueCount?cues[0]:cue;
        if(!cueCount) cue=Action::Idle;
        if(cueCount) {--cueCount;for(int i=0;i<cueCount;++i) cues[i]=cues[i+1];}
        return head;
    }
    bool lamp=false;
    uint16_t patrol=5;
    uint8_t song=0, queued=0;
    bool tapped=false;
    uint16_t showTicks=0;
    float knockAt=120,knockY=45;
    struct Flight {float x=0,y=0,delay=0,speed=0;};
    std::array<Flight,20> flights{};
    bool albumDirty=false;
    std::array<Swimmer,8> motion{};
    std::array<Pellet,6> food{};
    float bitePhase(int i) const {
        if(activity[i]==Activity::Eat)
            for(const auto& p:food) if(p.active && p.eater==i) return .43f-.13f*p.pull;
        return motion[i].afterBite;
    }
    std::array<Pellet,8> droppings{};
    float toyX=118, toyY=148, toySpeed=0, elapsed=0, nextSecond=0;
    unsigned pushes=0,wordTouches=0;
    std::array<float,3> nudge{},drift{};
    TextPosition wordPose(int slot,int margin=0,int lift=0) const {
        auto& word=floatingText.items[slot];
        auto pos=textPosition(word,slot,elapsed,margin,lift);
        const float edge=margin+word.width*.5f+2;
        pos.x=std::clamp(pos.x+drift[slot],edge,240-edge);
        return pos;
    }
    Water water{};
    float startled=0,beamBias=0;
    // Transient only. The saved clock, genes and environment reproduce the
    // same drives on reconnect without advancing a shared random generator.
    int forecastDay=-1;
    int seasonalAxis(int peak) const {
        const int day=forecastDay>=0?forecastDay:int(state.seconds/86400%365);
        const int distance=std::abs(day-peak);
        return 8-(16*std::min(distance,365-distance)+91)/182;
    }
    int habitatCover(const Gene& gene) const {
        const int home=homeX(gene.home);
        int cover=lagoon.shoal.enabled && std::abs(eco.places[3].x-home)<32 ? 3:0;
        for(int k=0;k<Garden::capacity;++k) {
            if(!planted(k) || carrying(k)) continue;
            const int proximity=std::max(0,48-std::abs(int(location(k).x)-home));
            cover+=growth(k)*proximity/720;
        }
        return std::min(cover,12);
    }
    uint16_t streamKey(uint16_t id) const {return id^lagoon.shoal.streamId();}
    Disposition response(unsigned i) const {return response(i,Disposition::of(eco.genes[i]));}
    Disposition response(unsigned i,Disposition base) const {
        const auto& g=eco.genes[i];const auto& a=state.stock[i];
        return base.adjusted(streamKey(g.id),state.seconds,seasonalAxis(200),seasonalAxis(109),
                    a.fullness,care.fish[i].stress,habitatCover(g),illuminated,a.health);
    }
    // Hold the ambient response for a simulation second. Retain the original
    // beat frequency so a change in energy cannot jump the stroke phase.
    struct Intent {
        Disposition traits{};
        uint8_t cadence=0;
        int8_t guard=-1;
        uint8_t playRoll=0,bid=0;
        std::array<uint8_t,5> choices{};
        uint16_t id=0;
    };
    std::array<Intent,8> intent{};
    uint32_t evaluatedAt=UINT32_MAX,observedRoster=0,observedGarden=0;
    void sampleIntent() {
        const bool refresh=evaluatedAt!=state.seconds || observedRoster!=roster ||
                           observedGarden!=lagoon.garden.revision;
        for(unsigned i=0;i<intent.size();++i) {
            const auto& gene=eco.genes[i];
            if(state.stock[i].life!=Life::Fish) {intent[i].id=0;continue;}
            if(refresh || !intent[i].id || intent[i].id!=gene.id) {
                const auto base=Disposition::of(gene);
                auto& data=intent[i];
                data.traits=response(i,base);data.cadence=base.energy;data.id=gene.id;
                data.guard=int8_t(guardedEgg(i));
                const auto key=streamKey(gene.id);
                data.playRoll=Disposition::roll(key,state.seconds/7,6);
                data.bid=Disposition::roll(key,state.seconds/7,43);
                const auto window=(state.seconds+gene.id%7)/(5+gene.id%5);
                for(unsigned k=0;k<data.choices.size();++k)
                    data.choices[k]=Disposition::roll(key,window,k+12);
            }
        }
        evaluatedAt=state.seconds;observedRoster=roster;observedGarden=lagoon.garden.revision;
    }
    #include "lagoon.inc"
    void splash(int x=120,int y=45) {
        if(care.rest || startled>0) return;
        knockAt=x;knockY=y;startled=1.1f;
        // Sample the threat just once. A fish crossing the tap during a turn
        // must not reverse its escape vector in the next frame.
        float center=0;
        int count=0;
        for(int j=0;j<12;++j) if(lagoon.shoal.age[j]>10) {center+=school[j].x;++count;}
        if(count) center/=count;
        for(int i=0;i<20;++i) {
            const bool small=i>=8;
            const float px=small?school[i-8].x:motion[i].x;
            const float py=small?school[i-8].y:motion[i].y;
            const float dx=px-x,dy=py-y;
            const float range=std::sqrt(dx*dx+dy*dy);
            const float distance=std::min(1.f,range/185.f);
            float side=std::abs(dx)<4?(i%2?1.f:-1.f):(dx<0?-1.f:1.f);
            float rise=std::abs(dy)<12?(i%3?1.f:-1.f):(dy<0?-1.f:1.f);
            if(small && std::abs(dy)>28) rise=(i%3==1 || i%5==0)?-1.f:1.f;
            if(small && std::abs(dx)>40 && (px-center)*side<0) {
                // A small lateral correction toward the school is shorter
                // than a body length. Dive instead of undoing a fresh turn.
                const auto& m=school[i-8];
                side=m.hold>0 && m.direction*side<0?0.f:side*.12f;
            }
            if(py>173) rise=-1;
            if(py<74+water.drop) rise=1;
            const float clearance=small?20.f:42.f;
            if((px<clearance && side<0) || (px>240-clearance && side>0)) side=-side*.52f;
            const float fan=small?.28f+.23f*((i*7)%5):1.f;
            flights[i]={px+side*(small?48:40),py+rise*42*fan,
                        .065f*distance+.012f*(i%4),small?71.f-25*distance:84.f-32*distance};
            if(!small && state.stock[i].life==Life::Fish) {
                const auto nature=response(i);
                auto& escape=flights[i];
                // Skittish fish dive early and far. Confident ones still
                // visibly react, but recover after a shorter sidestep.
                const float alarm=(100-nature.bold)*.01f;
                escape.delay+=.095f*(1-alarm);
                escape.speed*=.89f+.45f*alarm;
                escape.x=px+(escape.x-px)*(.70f+.74f*alarm);
                escape.y=py+(escape.y-py)*(.80f+.58f*alarm);
            }
            if(!small && state.stock[i].life==Life::Fish && range<90) {
                auto& stress=care.fish[i].stress;
                // Repeated taps cannot push a healthy fish into the damage band.
                if(stress<60) stress=std::min(60,int(stress)+int(12-6*distance));
            }
        }
    }
    static constexpr int swimDepth[]={75,111,152,74,127,159,96,136};
    Tank() {
        constexpr int startX[]={153,63,42,57,174,139,119,194};
        constexpr int startGrowth[]={30,27,10,18,14,24};
        for (unsigned i=0;i<motion.size();++i) {
            motion[i]={float(startX[i]),float(swimDepth[i]),i%2 ? -1.f : 1.f};
            motion[i].finPhase=i*.72f;
        }
        for(unsigned i=0;i<std::size(startGrowth);++i) {
            state.stock[i]=fry();
            state.stock[i].growth=startGrowth[i];
        }
        adoptLegacy(static_cast<const SnapshotV2&>(*this));
        // Initial stock only. Restoring any generation of a saved aquarium
        // replaces this roster and keeps its original discoveries.
        eco.seen &= 0x0f;
        for(int i:{4,5}) {
            auto& g=eco.genes[i];
            g.shape=i==4?mantaKind:jellyKind;
            g.pigment=i==4?1:5;
            eco.discover(g.shape);
        }
        for(int i=0;i<6;++i) {
            motion[i].z=Swimmer::course(eco.genes[i].id,0);
            diary(eco.genes[i].id);
        }
    }
    // Admit into a genuinely empty seat only. Eggs, visitors and resting
    // animals retain their identities. The caller advances the roster.
    bool admit(int kind) {
        if(kind!=mantaKind && kind!=jellyKind) return false;
        for(int i=0;i<int(state.stock.size());++i) {
            if(state.stock[i].life!=Life::Empty) continue;
            const uint16_t id=nextFishId();
            const bool ray=kind==mantaKind;
            state.stock[i]=fry();
            care.fish[i]={0,0,0,180};
            eco.genes[i]={id,0,0,uint8_t(kind),uint8_t(ray?1:5),0,
                          uint8_t(Disposition::mix(id)%4),1,uint8_t(i%3)};
            vacate(i);
            motion[i].finPhase=float(id%31)*.2f;
            eco.discover(kind);diary(id);
            return true;
        }
        return false;
    }
    static Animal fry() { return {Life::Fish,60,8,100,0,0}; }
    uint16_t nextFishId() {
        // Reuse a retired number only after it has left all current fish
        // and their recorded parents, including rested or swapped fish.
        for(;;) {
            const uint16_t id=eco.nextId();
            const auto references=[id](const Gene& g) {return g.id==id || g.mother==id || g.father==id;};
            const auto any=[&](const auto& group) {return std::any_of(group.begin(),group.end(),references);};
            if(any(eco.genes) || any(eco.held) || any(eco.visitors) || history(id)) continue;
            if(std::any_of(refuge.begin(),refuge.end(),[&](const RefugeFish& fish){return references(fish.gene);})) continue;
            return id;
        }
    }
    int count(Life life) const {
        return std::count_if(state.stock.begin(),state.stock.end(),[life](const auto& a){return a.life==life;});
    }
    void sumDirt() {
        state.waste=std::min(100,care.bed[0].dirt+care.bed[1].dirt+care.bed[2].dirt);
    }
    void addDirt(float x,int amount) {
        const int column=std::clamp(int(x),0,239);
        auto& b=care.bed[column/80];
        int added=std::clamp(amount,0,100-b.dirt);
        b.dirt+=added;deposits.bottom[column]+=added;sumDirt();
    }
    void clean() {
        for(auto& b:care.bed) b.dirt=0;
        deposits.bottom={};sumDirt();
    }
    void migrate(const Save& old) {
        SnapshotV2 v;v.state=old;v.care.bed[1].dirt=old.waste;adoptLegacy(v);
    }
    static constexpr uint16_t danceOff=0xdafe;
    bool autoDanceEnabled() const {return lagoon.garden.externalDanceSetting!=danceOff;}
    void setAutoDance(bool enabled) {lagoon.garden.externalDanceSetting=enabled?0:danceOff;}
    bool toyEnabled() const {return state.toySetting!=Save::toyOff;}
    void setToyEnabled(bool on) {
        if(toyEnabled()==on) return;
        state.toySetting=on?0:Save::toyOff;
        toySpeed=0;
        if(on) toyX=120;
    }
    void chooseToy(int id) {
        if(!toyEnabled() || id<0 || id>2) return;
        state.toy=id;toyX=120;toySpeed=18;
    }
    void changeToy() {chooseToy((state.toy+1)%3);}
    bool day(const Climate& c) const {
        return c.weather.sky==Sky::Unknown?state.seconds%86400<50400:c.weather.day;
    }
    static bool darkOverride(const Climate& c) {
        return c.lamp==2 && c.sensors.lux<0 && c.sensors.cameraLevel<0;
    }
    bool lit(const Climate& c) const {
        return lamp || (c.lit() && (day(c) || c.lamp==1 || c.sensors.lux>=0 || c.sensors.cameraLevel>=0));
    }
    void setAuto(bool on) {
        care.automatic=on;
        patrol=1;
        if(!on) {lamp=false;deferred={};}
    }
    int hungriest() const {
        int target=-1;
        for(int i=0;i<8;++i) {
            const auto& f=state.stock[i];
            if(f.life!=Life::Fish || f.fullness>=95) continue;
            if(target<0 || f.fullness<state.stock[target].fullness ||
               (f.fullness==state.stock[target].fullness && f.health<state.stock[target].health)) target=i;
        }
        return target;
    }
    int metric(Action a,int z) const {
        switch(a) {
        case Action::Feed:case Action::Nursery:return state.stock[z].fullness;
        case Action::Light:return lamp;
        case Action::Heat:case Action::Cool:return care.water10/10;
        case Action::Air:return care.oxygen;
        case Action::Rinse:return care.clog;
        case Action::Filter:case Action::Exchange:return care.dissolved;
        case Action::Refill:return care.level;
        case Action::Wipe:return care.bed[z].film;
        case Action::Trim:return growth(z);
        case Action::Leaves:return care.bed[z].leaves;
        case Action::Vacuum:return care.bed[z].dirt;
        case Action::Settle:return care.fish[z].stress;
        case Action::Rescue:return count(Life::Fish);
        default:return 0;
        }
    }
    bool start(Action a,int z=0,int x=-1,int tile=-1,const Deposits* planned=nullptr) {
        if(job.action!=Action::Idle || a==Action::Idle || a>=Action::Total || z<0 || z>=8) return false;
        if((a==Action::Vacuum || a==Action::Wipe || a==Action::Leaves) && z>=3) return false;
        if(pausedExchange.action!=Action::Idle && (a==Action::Exchange || a==Action::Refill)) return false;
        if(a==Action::Trim) {
            if(!planted(z) || guardedRoot(z)) return false;
            transplant=-1;
        }
        if(tile!=-1 && (a!=Action::Wipe || tile<0 || tile>=12)) return false;
        if((a==Action::Trim && metric(a,z)<=48) || (a==Action::Air && care.oxygen>=100) ||
           (a==Action::Heat && care.water10>=250) || (a==Action::Cool && care.water10<=250) ||
           (a==Action::Refill && care.level>=100) || (a==Action::Rinse && !care.clog) ||
           ((a==Action::Exchange || a==Action::Filter) && !care.dissolved)) return false;
        if(CleaningPass::handles(a)) {
            if(!metric(a,z)) return false;
            eco.plants[z].sync(care.bed[z].film);
            deposits.sync(care,eco);
            pass.plan(planned?*planned:deposits,a,z,tile);
            if(!pass.length) return false;
        }
        if(a==Action::Feed || a==Action::Nursery) {
            if(care.oxygen<28 || care.mealWait || hungriest()<0) return false;
            z=hungriest();
            a=state.stock[z].growth<25?Action::Nursery:Action::Feed;
            // One portion per resident. Unclaimed food really sinks, including manual meals.
            // Give the two other drops to the hungriest remaining diners.
            // A fish late in the roster must also get a chance at a meal.
            unsigned selected=0;
            for(int n=0;n<3;++n) {
                int i=n==0?z:-1;
                for(int step=1;n && step<8;++step) {
                    const int j=(z+step)%8;
                    const auto& candidate=state.stock[j];
                    if((selected&(1u<<j)) || candidate.life!=Life::Fish || candidate.fullness>=72) continue;
                    if(i<0 || candidate.fullness<state.stock[i].fullness) i=j;
                }
                if(i<0) break;
                selected|=1u<<i;
                // Keep the tap as the first drop. Scatter the next portions
                // toward open water, so three diners need not share one point.
                float drop=motion[i].x+motion[i].direction*mouthReach(i);
                if(x>=0) {
                    constexpr float spread=28;
                    drop=std::clamp(x,18,222);
                    if(drop<18+spread) drop+=n*spread;
                    else if(drop>222-spread) drop-=n*spread;
                    else if(n==1) drop+=motion[i].x<drop?-spread:spread;
                    else if(n==2) drop+=food[1].x<drop?spread:-spread;
                }
                food[n]={std::clamp(drop,18.f,222.f),
                          float(36+(100-care.level)/2),true,i};
            }
            dinerId=0;servedPortion=false;care.mealWait=90;
        }
        if(a==Action::Rescue && count(Life::Empty)!=8) return false;
        settlingId=a==Action::Settle?eco.genes[z].id:0;
        job={a,uint8_t(z),0,uint8_t(metric(a,z))};jobElapsed=0;++startedJobs;
        job.tile=tile;
        if(!CleaningPass::handles(a) && a!=Action::Trim) signal(a);
        if(a==Action::Rescue) {
            ++roster;
            for(int i:{0,1}) {vacate(i);state.stock[i]=fry();care.fish[i]={0,0,0,180};eco.genes[i]={nextFishId(),0,0,uint8_t(i),uint8_t(i)};diary(eco.genes[i].id);eco.seen|=1<<i;}
        }
        if(a==Action::Rescue) habitatsChanged();
        if(a==Action::Light) lamp=true;
        return true;
    }
    // Drawings face right in the editor. Use the leading ink point,
    // including its vertical offset, instead of guessing a mouth at mid-height.
    Snout lipAt(int i,const Swimmer& m) const {
        const auto& a=state.stock[i];
        const auto design=care.fish[i].design;
        if(!design || !album.drawings[design-1].size) return Snout::at(m,Snout::width(a.growth,eco.genes[i].shape),eco.genes[i].shape);
        const auto& sketch=album.drawings[design-1];
        const auto fit=sketch.fit(a.growth);
        float half=1;
        Point tip=sketch.path[0];
        for(unsigned j=0;j<sketch.size;++j) {
            const auto p=sketch.path[j];
            half=std::max(half,std::abs(p.x-fit.x)*fit.scale);
            if(p.x>tip.x || (p.x==tip.x && std::abs(p.y-fit.y)<std::abs(tip.y-fit.y))) tip=p;
        }
        return m.inkPoint((tip.x-fit.x)*fit.scale,(tip.y-fit.y)*fit.scale*.66f,half);
    }
    float mouthReach(int i) const {
        const auto& a=state.stock[i];
        const auto design=care.fish[i].design;
        if(!design) return motion[i].projection()*Snout::width(a.growth,eco.genes[i].shape)*mouthProfiles[eco.genes[i].shape].reach/54.f;
        auto& sketch=album.drawings[design-1];
        const auto fit=sketch.fit(a.growth);
        float span=0;
        for(int j=0;j<sketch.size;++j) span=std::max(span,std::abs(sketch.path[j].x-fit.x)*fit.scale);
        return motion[i].projection()*std::clamp(span,2.f,29.f);
    }
    bool feed(int x=-1) {return count(Life::Empty)==8?start(Action::Rescue):start(Action::Feed,0,x);}
    int dirtiest() const {
        int z=0;
        for(int i=1;i<3;++i) if(care.bed[i].dirt>care.bed[z].dirt) z=i;
        return z;
    }
    bool sweep(Action a,uint8_t zones=7,const Deposits* plan=nullptr) {
        if(job.action!=Action::Idle || !CleaningPass::handles(a)) return false;
        for(int z=0;z<3;++z) if((zones&(1<<z)) && start(a,z,-1,-1,plan)) {
            remainingZones=zones&~((2<<z)-1);
            return true;
        }
        return false;
    }
    // Sample the same path that the renderer draws. A slow frame must not
    // skip a speck or remove the next pile before the tool reaches it.
    void contact(float age) {
        const auto a=job.action;
        if(!CleaningPass::handles(a)) return;
        const int z=job.zone;
        auto& bed=care.bed[z];
        const int until=std::min(8*CleaningPass::rate,int((age-pass.startPhase)*CleaningPass::rate+.001f));
        while(pass.tick<until) {
            ++pass.tick;
            const auto tip=pass.position(jobAge());
            if(!tip.contact) continue;
            const int x=int(std::round(tip.x)),y=int(std::round(tip.y));
            int removed=0;
            if(a==Action::Wipe) {
                const int cell=pass.strokes[tip.target].cell;
                auto& mask=deposits.glass[z*12+cell];
                for(int k=0;k<12;++k) if((mask&pass.targets.glass[z*12+cell]&(1<<k)) &&
                      std::abs(Deposits::speckX(z,cell,k)-x)<=10 &&
                      std::abs(Deposits::speckY(cell,k)-y)<=2) {
                    mask&=~(1u<<k);pass.targets.glass[z*12+cell]&=~(1u<<k);++removed;
                    pass.recordPickup(cell*12+k,0);
                }
                eco.plants[z].cells[cell]-=removed;bed.film-=removed;
            } else {
                const bool net=a==Action::Leaves;
                const auto& stroke=pass.strokes[tip.target];
                int left=std::max({z*80,x-2,int(stroke.x)});
                int right=std::min({z*80+79,x+2,int(stroke.endX)});
                for(int u=left;u<=right;++u) {
                    if(net && u%5!=2) continue;
                    auto& pile=net?deposits.leaves[u/5]:deposits.bottom[u];
                    const int height=net?199:Deposits::floorY(u);
                    auto& target=net?pass.targets.leaves[u/5]:pass.targets.bottom[u];
                    int n=std::min(pile,target);
                    if(!n || std::abs(height-y)>3) continue;
                    removed+=n;pass.pickupX=u;pass.pickupY=height;pile-=n;target-=n;
                    pass.recordPickup(net?u/5:u,pile);
                }
                if(net) bed.leaves-=removed;
                else if(removed) {bed.dirt-=removed;sumDirt();}
            }
            if(!removed) continue;
            pass.removed+=removed;pass.lastPickup=pass.tick;
            if(pass.tick-pass.lastSound>=36) {signal(a);pass.lastSound=pass.tick;}
        }
    }
    bool carrying(int slot) const {
        return job.action==Action::Trim && job.age>=5 && job.age<7 && transplant==slot;
    }
    int trimHeight(int z) const {
        return Garden::height(species(z),48);
    }
    void work() {
        const auto a=job.action;
        if(a==Action::Idle) return;
        const auto z=job.zone;
        const int age=++job.age;
        contact(float(age));
        if(age==4 && !CleaningPass::handles(a) && a!=Action::Trim &&
           a!=Action::Light && a!=Action::Settle && a!=Action::Rescue &&
           a!=Action::Feed && a!=Action::Nursery) signal(a==Action::Exchange?Action::Refill:a);
        switch(a) {
        case Action::Heat:care.water10=std::min(250,care.water10+5);break;
        case Action::Cool:care.water10=std::max(250,care.water10-5);break;
        case Action::Air:care.oxygen=std::min(100,care.oxygen+7);break;
        case Action::Filter:care.dissolved=std::max(0,care.dissolved-(care.clog>70?1:3));break;
        case Action::Rinse:
            care.clog=std::max(0,care.clog-12);
            if(age==4) eco.biofilm=std::max(20,eco.biofilm-8);
            break;
        case Action::Exchange:
            if(age<=3) care.level=std::max(0,care.level-5);
            else care.level=std::min(100,care.level+4);
            if(age==4) {care.dissolved/=2;eco.nutrients=std::max(12,eco.nutrients*3/4);}
            break;
        case Action::Refill:care.level=std::min(100,care.level+4);break;
        case Action::Trim:if(age==5) {
            if(growth(z)<=48 || occupiedRoot(z)) {finishPass();return;}
            if(transplant>=0) {
                if(spaceFor(species(z),destination)!=transplant) {finishPass();return;}
                // Commit both halves of the cut together, including on power loss.
                setRoot(transplant,species(z),destination);Ecosystem::increment(eco.divisions);
            }
            growth(z)=48;signal(Garden::floating(species(z))?Action::Leaves:a);
            root(z).shoots=std::min(3,int(root(z).shoots));
            ++lagoon.garden.revision;
            Ecosystem::increment(eco.trimmed);
        } else if(age==7 && job.before>48 && !Garden::floating(species(z))) {
            deposits.shed(care,location(z).x-4);
            if(transplant<0) deposits.shed(care,location(z).x+4);
        }break;
        case Action::Settle:
             if(state.stock[z].life!=Life::Fish || eco.genes[z].id!=settlingId) {finishPass();return;}
             care.rest=180;care.fish[z].stress=std::max(0,care.fish[z].stress-8);break;
        default:break;
        }
        const bool handled=CleaningPass::handles(a);
        if(handled ? age-pass.startPhase<pass.duration() :
           age<((a==Action::Feed || a==Action::Nursery)?18:8)) return;
        if((handled && pass.removed) || (a==Action::Trim && metric(a,z)<job.before)) {
            if(!careTask()) eco.mission(1);
            eco.award(3);
        }
        if(taskReached(illuminated || lamp)) eco.mission(1);
        if((a==Action::Feed || a==Action::Nursery) && !servedPortion) {
            if(!std::any_of(food.begin(),food.end(),[](const Pellet& p){return p.active;})) care.mealWait=0;
            finishPass();return;
        }
        if(!handled || pass.removed) {
            // Stress falls each second. Count only a completed session, even after emergency care.
            if(a==Action::Settle) restFor(settlingId);
            if(a==Action::Feed || a==Action::Nursery) record(a,eatenBefore,eatenAfter,eatenSlot,false,dinerId);
            else record(a,job.before,metric(a,z),a==Action::Trim?gardenZone(z):z,false,a==Action::Settle?settlingId:0);
        }
        finishPass();
    }
    void finishPass() {
        const auto action=job.action;
        const auto zones=remainingZones;
        job={};remainingZones=0;
        if(zones) {
            // A multi-zone pass has one start time. Later arrivals wait.
            auto pending=pass.targets;
            intersect(pending,deposits);
            if(sweep(action,zones,&pending)) return;
        }
        pass={};++completedJobs;
    }
    bool resumeExchange() {
        if(pausedExchange.action!=Action::Exchange || job.action!=Action::Idle) return false;
        job=pausedExchange;pausedExchange={};jobElapsed=pausedElapsed;
        ++startedJobs;
        signal(job.age<4?Action::Exchange:Action::Refill);
        return true;
    }
    void inspect(const Climate& c) {
        // Turning off automation stops new work. Finish an interrupted water change.
        if(!care.automatic) {
            if(care.oxygen>=28) resumeExchange();
            return;
        }
        int i=hungriest();
        const auto urgent=care.oxygen<28?Action::Air:
            care.water10<170?Action::Heat:care.water10>320?Action::Cool:
            care.dissolved>=90?Action::Exchange:
            i>=0 && state.stock[i].fullness<15 && !care.mealWait?Action::Feed:
            state.waste>=78?Action::Vacuum:Action::Idle;
        if(job.action!=Action::Idle) {
            if(urgent==Action::Idle || urgent==job.action || job.action==Action::Air ||
               (urgent!=Action::Air && (job.action==Action::Heat || job.action==Action::Cool)) ||
               ((urgent==Action::Vacuum || urgent==Action::Feed) && job.action==Action::Exchange)) return;
            // Keep one interrupted request. Recompute subsequent emergencies from sensors.
            if(job.action==Action::Exchange) {
                pausedExchange=job;pausedElapsed=jobElapsed;
            } else if(deferred.action==Action::Idle && job.action!=Action::Feed && job.action!=Action::Nursery &&
               job.action!=Action::Rescue && !(job.action==Action::Trim && job.age>=5)) {
                deferred=job;deferredZones=remainingZones;deferredFish=settlingId;
                deferredGarden=lagoon.garden.revision;deferredCut=transplant;deferredPlace=destination;
                pendingTargets=pass.targets;
            }
            if(job.action==Action::Feed || job.action==Action::Nursery) {
                if(!servedPortion) care.mealWait=std::min<int>(care.mealWait,22);
            }
            remainingZones=0;job={};pass={};++completedJobs;
            patrol=0;
        }
        // Fast path for urgent events. The full maintenance pass runs every four minutes.
        if(!count(Life::Fish) && !count(Life::Egg)) {start(Action::Rescue);return;}
        if(care.oxygen<28) {start(Action::Air);return;}
        if(care.water10<170 || care.water10>320) {start(care.water10<170?Action::Heat:Action::Cool);return;}
        if(resumeExchange()) return;
        if(care.dissolved>=90) {start(Action::Exchange);return;}
        if(i>=0 && state.stock[i].fullness<15 && !care.mealWait) {feed();return;}
        if(state.waste>=78) {start(Action::Vacuum,dirtiest());return;}
        if(deferred.action!=Action::Idle) {
            auto request=deferred;deferred={};
            const auto a=request.action;
            if(CleaningPass::handles(a)) {
                intersect(pendingTargets,deposits);
                if(start(a,request.zone,-1,request.tile,&pendingTargets)) {remainingZones=deferredZones;return;}
                if(deferredZones && sweep(a,deferredZones,&pendingTargets)) return;
            } else if(a==Action::Trim) {
                if(deferredGarden==lagoon.garden.revision && start(a,request.zone)) {
                    transplant=deferredCut;destination=deferredPlace;return;
                }
            } else if((a!=Action::Settle || (deferredFish && eco.genes[request.zone].id==deferredFish)) &&
                      start(a,request.zone)) return;
        }
        if(patrol) return;
        Action a=Action::Idle;int z=0;
        if(care.water10<218) a=Action::Heat;
        else if(care.water10>285) a=Action::Cool;
        else if(care.oxygen<58) a=Action::Air;
        else if(day(c) && !lit(c) && !darkOverride(c)) a=Action::Light;
        else if(i>=0 && !care.mealWait && state.stock[i].fullness<(day(c)?43:25)) {feed();return;}
        else if(care.level<90) a=Action::Refill;
        else if(care.dissolved>=64) a=Action::Exchange;
        else if(care.clog>=70) a=Action::Rinse;
        else if(state.waste>=25) {a=Action::Vacuum;z=dirtiest();}
        else if(care.dissolved>=35) a=Action::Filter;
        else {
            for(int j=0;j<8 && a==Action::Idle;++j)
                if(care.fish[j].stress>=45 || (state.stock[j].life==Life::Fish && state.stock[j].health<65 && !care.rest))
                    {a=Action::Settle;z=j;}
            for(int j=0;j<3 && a==Action::Idle;++j) {
                auto b=care.bed[j];z=j;
                if(b.leaves>=2) a=Action::Leaves;
                else if(b.film>=48) a=Action::Wipe;

            }
        }
        if(a==Action::Idle) {
            if(journal.replant && day(c) && lit(c) && thickest()<0 && plantAvailable(0)) {
                patrol=240;return;
            }
            auto& group=lagoon.shoal;
            group.ensureClutch();
            if(group.enabled && group.mode!=2 && group.occupied()<2 && rescueGroup()) {patrol=240;return;}
            if(group.enabled && group.energy<43 && feedGroup()) {patrol=90;return;}
            for(int k=0;k<Garden::capacity;++k) if(planted(k) && !guardedRoot(k) &&
                growth(k)>=(Garden::floating(species(k))?70:85)) {a=Action::Trim;z=k;break;}
        }
        if(a!=Action::Idle) {if(!start(a,z)) patrol=15;}
        else patrol=240;
    }
    // Keep the selected objective after completion until the next tank day.
    // The two low bits retain the existing water-care objective.
    static constexpr unsigned welcomeTask=4,plantTask=8;
    unsigned careTask() const {return journal.task&3u;}
    void habitatsChanged() {
        if(!(eco.missions&1)) {
            if(!count(Life::Fish)) journal.task|=welcomeTask;
            else if(journal.task&welcomeTask) eco.mission(0);
        }
        if(!(eco.missions&4)) {
            if(thickest()<0) journal.task|=plantTask;
            else if(journal.task&plantTask) eco.mission(2);
        }
    }
    bool taskReached(bool bright) const {
        return (careTask()==1 && care.oxygen>=58) || (careTask()==2 && bright) ||
               (careTask()==3 && care.level>=90);
    }
    void environment(const Climate& c) {
        forecastDay=c.weather.yearDay;
        const auto t=state.seconds;
        if(patrol) --patrol;
        if(care.mealWait) --care.mealWait;
        if(care.rest) --care.rest;
        if(!day(c) || c.lit() || darkOverride(c) || !care.automatic) lamp=false;
        if(t%60==0) {
            int room=c.hasTemperature()?std::clamp(c.temperature(),0,500):250;
            care.water10+=std::clamp(room-care.water10,-2,2);
            deposits.sync(care,eco);
            minuteGarden(c);
            if(t%86400==0) journal.task=0;
            habitatsChanged();
            if(!(eco.missions&2)) {
                const auto choose=[&](unsigned value){journal.task=(journal.task&~3u)|value;};
                // A newly urgent need may replace an unfinished task. Never revoke earned credit.
                if(taskReached(lit(c))) eco.mission(1);
                else if(care.oxygen<58) choose(1);
                else if(day(c) && !lit(c)) choose(2);
                else if(care.level<90) choose(3);
                else if(careTask()==2 && !day(c)) choose(0);
            }
            deposits.sync(care,eco);sumDirt();
            // A shrimp, snail or decomposition may have removed a planned target.
            // Never claim that work or vacuum a new deposit in its place.
            if(CleaningPass::handles(job.action)) {
                for(int i=0;i<240;++i) pass.targets.bottom[i]=std::min(pass.targets.bottom[i],deposits.bottom[i]);
                for(int i=0;i<48;++i) pass.targets.leaves[i]=std::min(pass.targets.leaves[i],deposits.leaves[i]);
                for(int i=0;i<36;++i) pass.targets.glass[i]&=deposits.glass[i];
                const auto z=job.zone;
                const bool empty=job.tile>=0?!deposits.glass[z*12+job.tile]:!metric(job.action,z);
                if(empty && !pass.removed) {
                    finishPass();
                    return;
                }
            }
        }
        if(!frameStep) work();
        inspect(c);
    }
    void second(const Climate& c) {
        ++state.seconds;
        if(lagoon.shoal.enabled) {
            ++lagoon.shoal.clock;
            if(lagoon.shoal.meal) --lagoon.shoal.meal;
        }
        if(state.breedingWait) --state.breedingWait;
        if(!frameStep) farewell.step(1.f);
        if(showTicks && !musicPaused && !farewell.active() && !--showTicks) {
            Ecosystem::increment(eco.concerts);eco.award(7);
            if(queued) {
                song=queued-1;showTicks=12;
                queued=waitingCount?waiting[0]:0;
                if(waitingCount) {--waitingCount;for(int i=0;i<waitingCount;++i) waiting[i]=waiting[i+1];}
            }
        }
        environment(c);
        if(state.seconds%30==0) for(auto& r:refuge) if(r.fish.life==Life::Fish) {
            if(r.resident.stress) --r.resident.stress;
            if(r.fish.health<100) ++r.fish.health;
            if(r.fish.fullness<55) ++r.fish.fullness;
            r.fish.digestion=0;
        }
        const bool unhealthy=care.water10<150 || care.water10>330 || care.oxygen<20 ||
                             care.dissolved>=90 || state.waste>=85;
        int parents=0,eligible[8]{};
        for(int i=0;i<8;++i) {
            auto& a=state.stock[i];
            auto& r=care.fish[i];
            if(a.life==Life::Empty) continue;
            if(r.settling) --r.settling;
            if(r.stress && state.seconds%(care.rest?2:8)==0) --r.stress;
            if(a.life==Life::Egg) {
                if(!unhealthy && lit(c) && ++a.eggSeconds>=75) {
                    ++roster;vacate(i);a=fry();diary(eco.genes[i].id);habitatsChanged();r.settling=180;Ecosystem::increment(eco.hatched);
                    eco.award(2);eco.discover(eco.genes[i].shape);
                    motion[i]={float(55+i*12),186,1};
                }
                continue;
            }
            if(a.fullness && state.seconds%180==0) --a.fullness;
            if(a.digestion && --a.digestion==0) {
                droppings[i]={motion[i].x-6*motion[i].direction,motion[i].y+4,true};
            }
            if(unhealthy || !a.fullness || r.stress>=85) {
                if(state.seconds%60==0 && a.health && (!care.automatic || a.health>1) && --a.health==0) {
                    ++roster;vacate(i);int seat=r.design-1;
                    a={};r={};eco.genes[i]={};
                    if(seat>=0) {returnedHome(eco.held[seat].id);eco.genes[i]=eco.held[seat];eco.held[seat]={};a=reserve[seat];r=reserveInfo[seat];reserve[seat]={};reserveInfo[seat]={};}
                    continue;
                }
            } else {
                if(state.seconds%20==0 && a.health<100) ++a.health;
                if(a.fullness>=35 && lit(c) && state.seconds%15==0 && a.growth<100) {
                    ++a.growth;
                    if(a.growth==65) diary(eco.genes[i].id).adultDay=today();
                    if(a.growth%25==0) {
                        auto& dates=journal.dates(diary(eco.genes[i].id));
                        switch(a.growth) {
                            case 25:dates.growth25=today();break;
                            case 50:dates.growth50=today();break;
                            case 75:dates.growth75=today();break;
                            case 100:dates.fullSize=today();break;
                        }
                    }
                }
                if(a.growth>=65 && a.fullness>=45 && a.health>=75 && !r.settling) {
                    eligible[parents++]=i;
                }
            }
        }
        if(parents>=2 && !state.breedingWait && lit(c) && state.waste<55 && care.dissolved<60) {
            for(int i=0;i<8;++i) if(state.stock[i].life==Life::Empty) {
                // Draw without replacement in stable identity order. A slot
                // change must not change the lottery or invert parent records.
                auto id=[&](int j){return eco.genes[j].id;};
                for(int k=1;k<parents;++k) {
                    int j=k;
                    while(j && id(eligible[j])<id(eligible[j-1])) {
                        std::swap(eligible[j],eligible[j-1]);--j;
                    }
                }
                unsigned weights[8]{},total=0;
                for(int k=0;k<parents;++k) {
                    int j=eligible[k];const auto& a=state.stock[j];
                    weights[k]=unsigned(100+a.health+a.fullness+response(j).social-care.fish[j].stress);
                    total+=weights[k];
                }
                int pair[2]{};
                for(unsigned n=0;n<2;++n) {
                    unsigned pick=Disposition::mix(state.seconds ^ eco.spawned*0x85ebca6bu ^
                              lagoon.shoal.streamId()*0x27d4eb2du ^ (n+1)*0x9e3779b9u)%total;
                    int j=0;
                    while(pick>=weights[j]) pick-=weights[j++];
                    pair[n]=eligible[j];total-=weights[j];weights[j]=0;
                }
                if(id(pair[0])>id(pair[1])) std::swap(pair[0],pair[1]);
                ++roster;state.stock[i]={};state.stock[i].life=Life::Egg;
                const Gene& first=eco.genes[pair[0]];const Gene& second=eco.genes[pair[1]];
                const unsigned seed=state.seconds+first.id*17+second.id*31+eco.spawned+lagoon.shoal.streamId();
                Gene child;
                child.id=nextFishId();child.mother=first.id;child.father=second.id;
                child.shape=seed%2?first.shape:second.shape;
                // Keep the first two hatchlings. A new tank starts with a
                // ray and a jelly, so its two displaced classic species
                // must remain discoverable after a resident goes to rest.
                if(eco.spawned<2) child.shape=uint8_t(6+eco.spawned);
                else for(int kind:{4,5}) {
                    if(eco.seen&(1u<<kind)) continue;
                    bool incubating=false;
                    for(int j=0;j<8;++j) if(j!=i && state.stock[j].life==Life::Egg &&
                                               eco.genes[j].shape==kind) incubating=true;
                    if(!incubating) {child.shape=uint8_t(kind);break;}
                }
                child.pigment=(seed&2)?first.pigment:second.pigment;
                child.mark=1+(first.mark+second.mark+seed)%3;
                child.temper=(seed%5==0)?(seed/3)%4:(seed&4?first.temper:second.temper);
                child.generation=std::min(255,1+std::max(first.generation,second.generation));
                child.home=(55+i*12)/80;eco.genes[i]=child;Ecosystem::increment(eco.spawned);
                care.fish[i]={0,0,uint8_t(child.pigment+1),0};state.breedingWait=1800;
                for(int parent:pair) {
                    state.stock[parent].fullness-=6;
                    auto& entry=diary(eco.genes[parent].id);
                    auto& n=entry.offspring;
                    if(!n) journal.dates(entry).firstChild=today();
                    if(n<65535) ++n;
                }
                break;
            }
        }
        if(lagoon.shoal.mode) seekPrey();
        if(eco.seen==255) eco.award(9);
        water.drop=(100-care.level)*.5f;
    }
    int guardedEgg(unsigned i) const {
        const auto id=eco.genes[i].id;
        for(size_t k=0;k<8;++k) if(state.stock[k].life==Life::Egg && id &&
           (eco.genes[k].mother==id || eco.genes[k].father==id)) return int(k);
        return -1;
    }
    int playVisitor(uint32_t cycle,bool sampled=false) const {
        if(care.oxygen<28 || startled>0 || care.rest) return -1;
        if(!toyEnabled() && std::none_of(floatingText.items.begin(),floatingText.items.end(),
                                       [](const auto& word){return word.id!=0;})) return -1;
        int best=-1,winner=-1;
        for(int i=0;i<8;++i) {
            const auto& a=state.stock[i];
            if(a.life!=Life::Fish || restingForCare(i) || hunts[i].active() || (sampled?intent[i].guard:guardedEgg(i))>=0) continue;
            const auto& g=eco.genes[i];
            const auto p=sampled?intent[i].traits:response(i);
            const auto& resident=care.fish[i];
            // One independent bid per play interval. A shy or hungry fish
            // can still win; no one inherits a turn from a former occupant.
            const int interest=p.curious+int(p.energy)/4+(a.growth<25?10:0)
                -resident.stress-std::max(0,55-int(a.fullness));
            const int chance=std::clamp(interest,8,120);
            const auto key=streamKey(g.id);
            if(int(sampled?intent[i].playRoll:Disposition::roll(key,cycle,6))>=10+chance/4) continue;
            const int score=int(sampled?intent[i].bid:Disposition::roll(key,cycle,43))*3+chance;
            if(score>best) {best=score;winner=i;}
        }
        return winner;
    }
    void steer(unsigned i,const std::array<Swimmer,8>& prev,float& tx,float& ty,const Disposition& p) {
        const auto& g=eco.genes[i];const auto& m=prev[i];
        if(const int k=intent[i].guard;k>=0) {
            tx=55+k*12+(eco.genes[k].mother==g.id?-20:20)+6*std::sin(elapsed);
            ty=169+6*std::sin(elapsed*.7f+i);activity[i]=Activity::Guard;return;
        }
        const int home=homeX(g.home);
        float distance=1e6f,best=1e6f;int neighbour=-1;
        for(unsigned j=0;j<8;++j) if(j!=i && state.stock[j].life==Life::Fish) {
            const float d=std::abs(prev[j].x-m.x)+std::abs(prev[j].y-m.y);
            const float score=d-(m.companion==int(j)?10.f:0.f);
            if(score<best) {neighbour=j;distance=d;best=score;}
        }
        motion[i].companion=neighbour;
        const auto& other=neighbour<0?m:prev[neighbour];
        const auto& r=care.fish[i];
        const int nerve=int(p.bold)-r.stress;
        // Independent, staggered decisions held for several seconds. A
        // changing distance cannot redraw a new personality every frame.
        auto roll=[&](unsigned stream){return int(intent[i].choices[stream-12]);};
        const bool wary=nerve<35 && (distance<45 || r.stress>6);
        const bool incumbent=roll(12)<int(p.territorial)-7;
        if(wary && roll(13)<65-nerve) {
            tx=home;ty=159+8*std::sin(elapsed*.6f+g.id%17);activity[i]=Activity::Hide;
        } else if(incumbent) {
            const float radius=24+.42f*(100-p.territorial);
            tx=home+radius*std::sin(elapsed*(.20f+.005f*intent[i].cadence)+g.id%19);
            activity[i]=Activity::Patrol;
            if(distance<54 && std::abs(other.x-home)<32 && nerve>32 && roll(14)<nerve*.58f) {
                tx=other.x;ty=other.y;activity[i]=Activity::Chase;
            }
        } else if(distance<68+.52f*p.social && roll(15)<p.social) {
            // Approach a parallel lane without reversing into oncoming fish.
            if(other.turn*m.direction>.45f)
                tx=m.x+m.direction*std::max(3.f,(other.x-m.x)*m.direction+12.f);
            const float join=.16f+.004f*p.social;
            ty+=join*(other.y-ty)+(g.id%2?8:-8);
            activity[i]=Activity::School;
        } else if(distance<85 && nerve>34 && roll(16)<(p.curious*nerve)/128) {
            tx=std::clamp(other.x-other.turn*12,Swimmer::leftWall+9,Swimmer::rightWall-9);
            ty=other.y+9;activity[i]=Activity::Chase;
        }
    }
    float passingDepth(unsigned i,const std::array<Swimmer,8>& prev,float goal) const {
        // Open a vertical lane before silhouettes touch. Combine constraints
        // from above and below instead of letting the last fish win.
        const auto& m=prev[i];
        float low=-1000,high=1000;
        for(unsigned j=0;j<prev.size();++j) if(j!=i && state.stock[j].life==Life::Fish) {
            const auto& p=prev[j];
            // Start moving aside sooner at high closing speeds, but leave a
            // departing pair alone. Use the same previous frame on both sides.
            const float closing=(p.x-m.x)*(m.vx-p.vx)>0 ? std::abs(m.vx-p.vx) : 0;
            const float dx=std::max(0.f,std::abs(m.x-p.x)-.44f*closing),dy=m.y-p.y;
            if(dx>=65 || std::abs(dy)>=40) continue;
            const float t=std::clamp((65.f-dx)/36.f,0.f,1.f);
            // At different distances the two silhouettes can pass closer.
            const float clearance=1-.17f*std::abs(m.z-p.z);
            const float gap=clearance*(19.f+std::min(3,int(state.stock[i].growth+state.stock[j].growth)/50))*t*t*(3-2*t);
            const float range=std::min(t,(40.f-std::abs(dy))*.06f);
            // Split a near tie by preferred lane before one fish has
            // drifted across the other. Both sides use the same ordering.
            bool above=dy<0;
            if(std::abs(dy)<2) {
                const auto a=intent[i].traits.depth;
                const auto b=intent[j].traits.depth;
                above=a==b?eco.genes[i].id<eco.genes[j].id:a<b;
            }
            const float limit=p.y+(above?-gap:gap);
            const float bound=goal+(limit-goal)*range;
            if(above) high=std::min(high,bound);
            else low=std::max(low,bound);
        }
        return low>high?(low+high)*.5f:std::clamp(goal,low,high);
    }
    // Service slow display transfers in simulation steps. Never throw away
    // time, or a loaded display will slow swimming and hunger together.
    void advanceFrame(uint64_t elapsedMs,const Climate& c) {
        while(elapsedMs) {
            const auto step=std::min<uint64_t>(125,elapsedMs);
            advance(float(step)/1000.f,c);
            elapsedMs-=step;
        }
    }
    void advance(float dt, const Climate& c) {
        elapsed+=dt;
        if(elapsed>=animationPeriod) elapsed-=animationPeriod;
        // Use the same elapsed clock for contact, sound, data and the renderer.
        if(job.action!=Action::Idle) {
            jobElapsed+=dt;
            while(job.action!=Action::Idle && jobElapsed+.00001f>=job.age+1.f) work();
            if(job.action!=Action::Idle) contact(jobElapsed);
        }
        farewell.step(dt);
        nextSecond+=dt;frameStep=true;
        while(nextSecond>=1.f) {nextSecond-=1.f;second(c);}
        frameStep=false;
        daylight=day(c);illuminated=lit(c);
        float targetLight=daylight?(illuminated?1.f:.38f):(illuminated?.55f:.12f);
        lightLevel+=(targetLight-lightLevel)*(1-std::exp(-dt*.42f));
        water.advance(c.weather.wind,elapsed,dt);
        startled=std::max(0.f,startled-dt);
        const int bias=c.sensors.lux<0 && c.sensors.cameraLevel>=0?c.sensors.lightBias:0;
        beamBias+=(bias-beamBias)*(1-std::exp(-dt));
        if(toyEnabled()) {
            toyY=144+std::sin(elapsed*.82f)*4.f+water.strength*4*std::sin(water.heave);
            toyX=std::clamp(toyX+(toySpeed+water.drift*5)*dt,17.f,223.f);
            if ((toyX<=17 && toySpeed<0) || (toyX>=223 && toySpeed>0)) toySpeed*=-.7f;
            toySpeed*=std::exp(-1.2f*dt);
        }
        for (auto& p:food) if (p.active) {
            if(p.eater>=0) {
                const auto& a=state.stock[p.eater];
                if(a.life==Life::Fish && a.fullness<96 && care.oxygen>=28 && startled<=.08f) continue;
                p.release();
            }
            p.x=std::clamp(p.x+water.drift*(1-p.y/235.f)*19*dt,8.f,232.f);
            p.y+=(p.target>=0 && state.stock[p.target].growth<25?9:11)*dt;
            if (p.y>=Deposits::floorY(int(p.x))) {p.active=false; addDirt(p.x,2);}
        }
        for (auto& p:droppings) if (p.active) {
            p.y+=8*dt;
            if (p.y>=Deposits::floorY(int(p.x))) {p.active=false;addDirt(p.x,5);}
        }
        for(int k=0;k<3;++k) {
            if(!floatingText.items[k].id) {nudge[k]=drift[k]=0;continue;}
            // Damped return to the word's own path after a playful tap.
            nudge[k]+=(-8*drift[k]-5*nudge[k])*std::min(.15f,dt);
            drift[k]+=nudge[k]*std::min(.15f,dt);
        }
        // Sample fast crossings along the path, even after a late LCD frame.
        // Advance timers, food, audio and jobs just once per outer frame.
        const int steps=leadHunter()>=0 ? std::max(1,int(std::ceil(dt*30.f))) : 1;
        for(int step=0;step<steps;++step) moveFish(dt/steps,c);
    }
    void moveFish(float dt,const Climate& c) {
        sampleIntent();
        moveSchool(dt);
        const auto previous=motion;
        const uint32_t cycle=state.seconds/7;
        const int visitor=playVisitor(cycle,true);
        for (unsigned i=0;i<motion.size();++i) {
            activity[i]=Activity::Swim;
            auto& a=state.stock[i]; if (a.life!=Life::Fish) continue;
            auto& m=motion[i];
            const auto& gene=eco.genes[i];
            const auto nature=intent[i].traits;
            const float lane=nature.depth;
            float tx=m.x+m.direction*28,ty=lane+(5+.09f*nature.energy)*std::sin(elapsed*.34f+gene.id%23);
            // Lower courses occasionally weave into the stems instead of
            // always skimming above the tips. The waterline is unchanged.
            if(lane>=127) {
                const float dip=.5f+.5f*std::sin(elapsed*.235f+2.4f*i);
                ty+=19.f*dip*dip;
            }
            // Only one swimmer visits the toy at a time. The others keep their
            // midwater and near-bottom courses, even when the toy is stationary.
            // Lower the middle lanes too: otherwise the leading fish of a
            // tight school blocks its neighbours from diving in rough water.
            ty+=water.strength*std::max(0.f,175-lane)*.40f;
            if(!lit(c)) ty+=10; // settle nearer the reef in dim light
            const bool resting=restingForCare(i);
            if(resting) {
                activity[i]=Activity::Rest;ty=166+4*std::sin(elapsed+i);
                tx=homeX()+10*std::sin(elapsed*.4f+i);
            }
            if(!resting) steer(i,previous,tx,ty,nature);
            if(care.oxygen<28) {ty=48+water.drop;activity[i]=Activity::Surface;}
            bool playing=visitor==int(i) && activity[i]!=Activity::Hide;
            int word=-1;
            if(playing) {
                const uint32_t choice=Disposition::mix(cycle*2654435761u+streamKey(gene.id)*7919u);
                if(!toyEnabled() || (choice>>30)!=0) for(int j=0;j<3;++j) {
                    int slot=(choice%3+j)%3;
                    if(!floatingText.items[slot].id) continue;
                    word=slot;
                    const auto target=wordPose(slot);
                    tx=target.x-m.direction*mouthReach(i);ty=target.y;
                    break;
                }
                if(word<0) {
                    playing=toyEnabled();
                    if(playing) {tx=toyX;ty=toyY;}
                }
                if(playing) activity[i]=Activity::Play;
            }
            if(!playing && !resting && care.oxygen>=28 && activity[i]!=Activity::Guard && activity[i]!=Activity::Hide &&
               lit(c) && std::abs(beamBias)>18 && Disposition::roll(streamKey(gene.id),state.seconds/6,77)<nature.curious) {
                // A few fish investigate the illuminated patch; food still wins.
                tx=122+beamBias*.85f+10*std::sin(elapsed*.56f+i);
                ty-=8*(1-water.strength);
            }
            const auto& hunt=hunts[i];
            const auto prey=hunt.prey;
            const float intake=hunt.intake;
            if(hunt.active()) {
                playing=false;activity[i]=huntActivity(i);
                const auto& target=school[prey];
                const float distance=target.x-m.x;
                const auto tip=lipAt(i,m);
                if(intake>0) {
                    // Carry the head through contact. Brake before swallowing.
                    tx=m.x+m.direction*(.45f+4.3f*std::max(0.f,1-3*intake));
                    ty=m.y+(target.y-m.y-tip.dy)*std::max(0.f,.64f-2*intake);
                } else {
                    // Lead a crossing target through the stroke, brake and
                    // visual lag. A fast vertical escape needs lead even if
                    // the two snouts have already drawn level horizontally.
                    const float lead=.15f+std::clamp((std::abs(distance)-23)*.002f,0.f,.1f);
                    const float reach=std::max(0.f,mouthReach(i)-3.f);
                    tx=distance*m.direction<0?target.x:m.x+m.direction*
                        std::max(0.f,std::abs(distance)+target.vx*m.direction*lead-reach);
                    ty=target.y+target.vy*lead-tip.dy;
                }
            }
            Pellet* nearest=nullptr;
            float distance=10000;
            for (auto& p:food) if (p.active && care.oxygen>=28 && m.afterBite<=0 && a.fullness<96) {
                if(p.eater==int(i)) {nearest=&p;break;}
                if(p.eater>=0) continue;
                float d=std::abs(p.x-m.x)+std::abs(p.y-m.y);
                // The intended diner has a head start, a nearer hungry neighbour can still intercept.
                if(p.target!=int(i) && p.target>=0) {
                    // Use the same appetite threshold as the portion planner.
                    // A satiated neighbour must not take another fish's portion.
                    if(a.fullness>=72 || a.digestion) continue;
                    // Protect the first ration of a starving resident.
                    const auto& diner=state.stock[p.target];
                    if(diner.fullness<25 || (diner.fullness<43 && (diner.growth<25 || a.fullness>diner.fullness))) continue;
                    d+=43.f-.30f*nature.bold;
                }
                if(d<distance) {distance=d;nearest=&p;}
            }
            m.afterBite=std::max(0.f,m.afterBite-dt);
            if (nearest) {
                activity[i]=Activity::Eat;ty=nearest->y;
                const float ahead=(nearest->x-m.x)*m.direction;
                const auto lip=lipAt(i,m);
                const float nose=care.fish[i].design?std::max(0.f,lip.dx*m.direction):mouthReach(i);
                ty-=lip.dy;
                tx=ahead<nose-4?m.x-m.direction*std::max(4.f,nose-ahead):nearest->x-m.direction*nose;
                if(ahead>=0 && ahead<nose-4 && std::abs(m.turn)>.8f) {
                    // Backwater gently until the snout, not the belly, meets the flake.
                    m.vx-=m.direction*std::min(12.f,dt*100);
                    tx=m.x;
                }
                // A flake belongs to one fish during suction. Keep it on
                // the moving lip for a rendered frame before crediting it.
                const float dx=m.visualX()+lip.dx-nearest->x;
                const float dy=m.visualY()+lip.dy-nearest->y;
                if(nearest->eater<0 && startled<=.08f && dx*dx+dy*dy<=64) nearest->eater=i;
                if(nearest->eater==int(i) && nearest->pull<1) {
                    nearest->pull=std::min(1.f,nearest->pull+dt/.20f);
                    tx=m.x;ty=m.y;
                } else if(nearest->eater==int(i)) {
                    m.afterBite=.30f;
                    nearest->x+=dx;nearest->y+=dy;
                    nearest->active=false;
                    const int preference=eco.genes[i].shape%3==0?2:1;
                    const int nutrition=lagoon.diet==0 || a.growth<25?26:lagoon.diet==preference?29:22;
                    const int before=a.fullness;
                    a.fullness=std::min(100,before+nutrition);
                    if(!dinerId) {
                        dinerId=eco.genes[i].id;
                        eatenBefore=before;eatenAfter=a.fullness;eatenSlot=i;
                    }
                    if (!a.digestion) a.digestion=24;
                    mealFor(eco.genes[i].id);
                    servedPortion=true;Ecosystem::increment(eco.meals);eco.mission(0);
                }
            } else if (playing && std::abs(tx-m.x)<13 && std::abs(ty-m.y)<11) {
                if(word>=0) {
                    if(std::abs(nudge[word])<2 && std::abs(drift[word])<2) {
                        nudge[word]=38*m.direction;++wordTouches;
                    }
                } else if(std::abs(toySpeed)<15) {toySpeed=46*m.direction;++pushes;}
            }
            const bool eating=nearest && nearest->eater==int(i);
            if(eating) {tx=m.x;ty=m.y;}
            const auto& flight=flights[i];
            if(flight.speed>0 && startled>.08f && startled<=1.1f-flight.delay && care.oxygen>=28) {
                activity[i]=Activity::Flee;
                tx=flight.x;ty=flight.y;
            }
            const bool urgent=nearest || hunt.active() || activity[i]==Activity::Flee || activity[i]==Activity::Surface;
            const unsigned id=eco.genes[i].id;
            const bool freeSwim=activity[i]==Activity::Swim || activity[i]==Activity::Patrol;
            // A pursuit keeps its real intercept speed and a stable
            // muzzle distance. Ordinary glides slow towards the far pane.
            if(!urgent && m.afterBite<=0) {
                const float depth=.68f*Swimmer::course(id,elapsed)+.0032f*(100-nature.bold);
                m.approachDepth(activity[i]==Activity::Hide?.94f:depth,dt);
                ty+=1.55f*std::sin(elapsed*(1.35f+.085f*(id%5))+id%19);
            }
            m.cruise(dt,id,freeSwim && !urgent && m.afterBite<=0 && !playing && !resting,tx,ty,nature.energy);
            if(!urgent && care.oxygen>=28 && activity[i]!=Activity::Guard) {
                if(m.afterBite>0) {
                    tx=m.x+m.direction*6;ty=m.y+3;
                    activity[i]=Activity::Swallow;
                }
                ty=passingDepth(i,previous,ty);
            }
            if(m.cruiseTime<0) activity[i]=Activity::Hover;
            // A fish keeps its own cadence across slot changes. Stroke power
            // depends on its task and can build up again after a glide.
            const float individual=.94f+.02f*((id*5u)%7);
            float thrust=1,pace=0;
            switch(activity[i]) {
                case Activity::Swim: pace=15.f+id%6;break;
                case Activity::School: pace=19.f+id%4;break;
                case Activity::Patrol: pace=14.f;break;
                case Activity::Hover: pace=13.f;break;
                case Activity::Guard: pace=12.f;break;
                case Activity::Hide: pace=43.f;break;
                case Activity::Rest: pace=6.f;break;
                case Activity::Play: pace=29.f;break;
                case Activity::Surface: pace=37.f;break;
                case Activity::Chase: pace=40.f;break;
                case Activity::Eat:
                    pace=eating?4.f:39.f+.16f*nature.bold+.21f*(96-a.fullness);
                    thrust=eating?.2f:1.18f;break;
                case Activity::Flee: {
                    const float age=1.1f-flight.delay-startled;
                    const float burst=std::clamp(1.28f-1.32f*age,0.f,1.f);
                    pace=flight.speed*(.38f+.62f*burst);
                    thrust=.42f+burst;break;
                }
                case Activity::Stalk: pace=4.f;thrust=.26f;break;
                case Activity::Ambush:
                    pace=70.f+.16f*nature.bold+.22f*(100-a.fullness);thrust=1.42f;break;
                case Activity::Hunt:
                    pace=39.f+.105f*nature.energy+.24f*(100-a.fullness)+.17f*std::abs(school[prey].vx);
                    thrust=1.12f;break;
                case Activity::Swallow:
                    if(hunt.active()) {
                        pace=4+25*std::max(0.f,1-3*intake);
                        thrust=std::max(.16f,1-2*intake);
                    } else {pace=8;thrust=.3f;}
                    break;
            }
            const bool manta=gene.shape==mantaKind && !care.fish[i].design;
            const bool glide=manta && freeSwim && !urgent && !resting && m.afterBite<=0;
            if(glide) {
                // The disc stays level as the leading edge sweeps. Only the
                // cruising gait changes. Preserve pursuit and escape speeds.
                const float stroke=std::sin(m.finPhase-.42f);
                pace*=(.36f+.0026f*nature.energy)*(1+.09f*stroke)*(.35f+.65f*m.drive);
                if(!illuminated) pace*=.72f;
                ty+=1.8f*std::cos(m.finPhase);
            } else if(!urgent && m.afterBite<=0) {
                const float phase=elapsed*(1.75f+.018f*intent[i].cadence+.05f*(id%7))+2.4f*(id%29);
                if(!resting) pace*=.69f+.0062f*nature.energy;
                const float pulse=std::sin(phase+.39f*std::sin(.485f*elapsed+i));
                const float coast=std::clamp(.5f+.72f*pulse,0.f,1.f);
                thrust=(.13f+1.56f*coast)*m.drive;
                pace*=((!illuminated && !playing)?.72f:1.f)*(.69f+.60f*coast)*m.drive;
            }
            if(!urgent && freeSwim && !resting && m.afterBite<=0) {
                if(gene.shape==jellyKind) {
                    const float pulse=std::sin(m.finPhase);
                    tx=m.x+(tx-m.x)*.32f+water.drift*9;
                    ty+=pulse*13;
                    pace*=.39f+.28f*(1-pulse);
                }
            }
            m.swim(dt,tx-m.x,ty-m.y,pace*individual*m.projection(),34.f+water.drop,urgent,thrust,
                   lagoon.shoal.enabled?&eco.places[3]:nullptr,manta);
        }
        mouthContact(dt);
    }
};
}
