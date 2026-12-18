// SPDX-License-Identifier: MIT
#pragma once
#include "deposits.hpp"
#include <limits>

namespace band {
// Simulation units are deliberately dimensionless. One update per game minute.
struct Patch {
    uint8_t kind=0,shoots=1,shade=0;
    std::array<uint8_t,12> cells{}; // 3 columns, 4 rows, top to bottom
    int cover() const {int sum=0;for(auto v:cells) sum+=v;return sum;}
    void spread(int seed,int units) {
        for(int k=0;k<units;++k) {
            int best=0,score=-100;
            for(int i=0;i<12;++i) {
                int neighbours=(i%3 && cells[i-1])+(i%3!=2 && cells[i+1])+
                               (i>=3 && cells[i-3])+(i<9 && cells[i+3]);
                int weight=(seed*7+i*17+k*23+i*seed)%13+3*neighbours-2*cells[i];
                if(cells[i]<12 && weight>score) {best=i;score=weight;}
            }
            if(score>-100) ++cells[best];
        }
    }
    void sync(uint8_t target) {
        if(cover()!=target) {cells={};spread(kind+3,target);}
    }
    void graze() {
        auto largest=std::max_element(cells.begin(),cells.end());
        if(*largest) --*largest;
    }
};
enum class Temper : uint8_t { School, Scout, Shy, Guard };
enum class Activity : uint8_t { Swim, School, Chase, Hide, Patrol, Guard, Eat, Rest, Surface, Play, Flee, Hover, Stalk, Ambush, Hunt, Swallow };
inline constexpr uint8_t mantaKind=8, jellyKind=9, speciesCount=10;
struct Gene {
    uint16_t id=0,mother=0,father=0;
    uint8_t shape=0,pigment=0,mark=0,temper=0,generation=1,home=0;
    bool valid() const {return shape<speciesCount && pigment<8 && mark<4 && temper<4 && home<3 && generation;}
};
// The persistent Gene stays byte-for-byte compatible. Derive each fish's
// disposition from its body type, inherited temper and immutable identity.
// Behaviour rolls use tank time, never a frame number, slot or shared RNG.
struct Disposition {
    uint8_t social,curious,bold,territorial,energy,depth;
    static uint32_t mix(uint32_t x) {
        x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;
        return x^(x>>16);
    }
    static unsigned roll(unsigned id,uint32_t window,unsigned stream) {
        return mix(id*0x9e3779b9u+window*0x85ebca6bu+stream)%100;
    }
    static Disposition of(const Gene& g) {
        // Same order as the native fish meshes. Depth is a preferred
        // cruising lane, never a boundary for feeding, flight or pursuit.
        static constexpr Disposition base[]={
            {46,65,89,18,59, 80}, // gold: first to the surface for food
            {96,48,53, 7,69,104}, // blue tang: travels alongside others
            {58,97,68,48,82,137}, // orange clown: playful reef explorer
            {22,24,54,72,15,112}, // gold angel: slow patrols, long pauses
            {78,35, 9, 6,96, 88}, // mint: fast, timid shoaler
            {13,81,95,36,91,147}, // violet: bold, inquisitive pursuer
            {16,40,88,97,64,158}, // red clown: defends a patch of reef
            {29,18,12,35,22,133}, // ice angel: cautious, prefers shelter
            {52,71,75,11,43,108}, // manta: long mid-water glides
            {17,19,22, 3,11, 86}  // jelly: pulse and drift

        };
        static_assert(std::size(base)==speciesCount);
        const auto p=base[g.shape%speciesCount];
        const auto t=Temper(g.temper);
        const unsigned seed=mix(g.id+65537u*g.mother+0x51ed270bu*g.father);
        const auto vary=[seed](int v,unsigned shift,int bias=0) {
            return uint8_t(std::clamp(v+bias+int((seed>>shift)&31)-15,1,99));
        };
        return {vary(p.social,0,t==Temper::School?22:-4),
                vary(p.curious,5,t==Temper::Scout?18:t==Temper::Shy?-10:0),
                vary(p.bold,10,t==Temper::Shy?-20:t==Temper::Guard?9:0),
                vary(p.territorial,15,t==Temper::Guard?23:-4),
                vary(p.energy,20,t==Temper::Scout?8:0),
                uint8_t(p.depth+int((seed>>25)%23)-11)};
    }
    // Smooth, reproducible value noise. Correlated drives persist through
    // multiple decisions without sharing a random stream between residents.
    static int drift(uint16_t id,uint32_t seconds,unsigned stream) {
        const unsigned span=90+id%61;
        const unsigned phase=seconds%span;
        const unsigned epoch=seconds/span;
        const auto sample=[&](unsigned n){return int(roll(id,n,stream))-50;};
        return (sample(epoch)*int(span-phase)+sample(epoch+1)*int(phase))/(int(span)*8);
    }
    Disposition adjusted(uint16_t id,uint32_t seconds,int summer,int spring,
                         int fullness,int stress,int shelter,bool bright,int condition) const {
        // Seasonal axes range from -8 to 8. Hunger increases food drive but
        // reduces play. Shelter matters more to a timid or territorial fish.
        const int hungry=(100-fullness)/6,alert=stress/6;
        const int explore=drift(id,seconds,201),company=drift(id,seconds,307);
        const int caution=alert+(100-condition)/9+(bright?0:4);
        auto score=[](int n){return uint8_t(std::clamp(n,1,99));};
        return {score(social+company+(alert*(100-bold))/100-hungry/3-shelter/3),
                score(curious+spring+explore-hungry/2-caution+shelter/2),
                score(bold+hungry/2-4+explore/2+summer/2-caution-shelter*(100-bold)/90),
                score(territorial+spring/2+shelter*(territorial+20)/100-hungry/3-company/2),
                score(energy+summer+explore+hungry/2-4-caution),
                depth};
    }
    unsigned huntingDrive() const {
        return 41u+(bold*7u+energy*2u+100u-social)/10u;
    }
    // Five 0..9 ratings, published together so LAN clients use the
    // firmware's actual traits, including for adopted and hand-drawn fish.
    unsigned ratings() const {
        return social/10+10*(curious/10)+100*(bold/10)+1000*(territorial/10)+10000*(energy/10);
    }
};
template<class Counter>
struct Cleaner {
    uint8_t zone=0,energy=80,rest=0;
    Counter meals=0;
};
struct Scenery {
    // Normalised tank coordinates. Roots and heavy objects stay on the substrate.
    uint8_t x=120,y=198;
    bool valid() const {return x>=24 && x<=216 && y>=162 && y<=202;}
};
template<class Counter,class Days>
struct AquariumEcology {
    uint32_t magic=0x52454633;
    uint16_t sequence=8;
    uint8_t nutrients=32,biofilm=60,theme=0;
    std::array<Patch,3> plants{{{0,2},{1,1},{2,3}}};
    std::array<Cleaner<Counter>,2> cleaners{{{0,80,0,0},{2,70,0,0}}}; // snail, shrimp
    std::array<Gene,8> genes{};
    std::array<Gene,4> held{},visitors{};
    std::array<Scenery,6> places{{{56,199},{118,199},{210,199},{87,199},{150,198},{187,199}}};
    uint16_t badges=0;
    Counter spawned=0,hatched=0,trimmed=0,concerts=0,meals=0,divisions=0;
    uint8_t seen=0,missions=0;
    Days completedDays=0;
    Counter stableMinutes=0;
    template<class T>
    static void increment(T& value) {if(value<std::numeric_limits<T>::max()) ++value;}
    void import(const AquariumEcology<uint16_t,uint8_t>& old) {
        magic=old.magic;sequence=old.sequence;
        nutrients=old.nutrients;biofilm=old.biofilm;theme=old.theme;
        plants=old.plants;genes=old.genes;held=old.held;visitors=old.visitors;places=old.places;
        for(size_t i=0;i<cleaners.size();++i) {
            const auto source=old.cleaners[i];
            cleaners[i]={source.zone,source.energy,source.rest,source.meals};
        }
        badges=old.badges;spawned=old.spawned;hatched=old.hatched;trimmed=old.trimmed;
        concerts=old.concerts;meals=old.meals;divisions=old.divisions;
        seen=old.seen;missions=old.missions;completedDays=old.completedDays;stableMinutes=old.stableMinutes;
    }
    uint16_t nextId() {if(!++sequence) sequence=1;return sequence;}
    void award(int bit) {badges|=uint16_t(1u<<bit);}
    void mission(int bit) {
        uint8_t old=missions;
        missions|=uint8_t(1<<bit);
        if(old!=7 && missions==7) {increment(completedDays);award(8);}
    }
    // The water palette remains independent when switching skins. Bits
    // 11 and 12 of the badge word record encounters past the original eight.
    static constexpr unsigned neonBit=0x80;
    unsigned palette() const {return theme&3;}
    bool neon() const {return theme&neonBit;}
    void setNeon(bool on) {theme=palette()|(on?neonBit:0);}
    void discover(unsigned k) {
        if(k<8) seen|=uint8_t(1u<<k);
        else if(k<speciesCount) award(11+k-8);
    }
    unsigned discovered() const {return seen|((badges>>11&3u)<<8);}
    bool unlocked(int id) const {
        return id<2 || (id==2 && (badges&1)) || (id==3 && (badges&(1<<2)));
    }
    bool valid() const {
        if(magic!=0x52454633 || (theme&~(neonBit|3u)) || nutrients>100 || biofilm>100 || missions>7) return false;
        for(auto p:plants) {
            if(p.kind>2 || p.shoots>5 || p.cover()>100) return false;
            for(auto n:p.cells) if(n>12) return false;
        }
        for(auto c:cleaners) if(c.zone>2 || c.energy>100 || c.rest>60) return false;
        for(auto g:genes) if(!g.valid()) return false;
        for(auto g:held) if(!g.valid()) return false;
        for(auto g:visitors) if(!g.valid()) return false;
        for(auto p:places) if(!p.valid()) return false;
        return true;
    }
    void forage(Habitat& h,int index,uint32_t minute) {
        auto& pet=cleaners[index];
        if(pet.rest) {--pet.rest;pet.energy=std::min(100,pet.energy+3);return;}
        if(!pet.energy) {pet.rest=index?12:18;return;}
        --pet.energy;
        if(minute%(index?5:9)) return;
        auto food=[&](int z){return index?h.bed[z].dirt:h.bed[z].film;};
        int target=pet.zone;
        for(int i=0;i<3;++i) if(food(i)>food(target)) target=i;
        if(target!=pet.zone || !food(target)) {
            pet.zone=target!=pet.zone?target:(target+1)%3;
            return;
        }
        if(index) --h.bed[target].dirt;
        else {plants[target].graze();h.bed[target].film=plants[target].cover();}
        increment(pet.meals);pet.energy=std::min(100,pet.energy+3);
        if(cleaners[0].meals>=3 && cleaners[1].meals>=3) award(5);
    }
    void grow(Habitat& h,Patch& p,uint8_t& growth,int z,int x,uint32_t minute,bool light,bool daytime,Deposits* map,int species=-1) {
        const bool suitable=h.water10>=180 && h.water10<=310 && h.dissolved<75 && h.level>=70;
        const bool growing=light && suitable;
        // A normal dark period is rest. Only missed daylight and adverse
        // water conditions accumulate stress. Oxygen use continues at night.
        if(growing) p.shade=0;
        else if((daytime || !suitable) && minute%10==0) p.shade=std::min(255,p.shade+1);
        constexpr int interval[]={6,4,8,3,12,8,6,4,2,8,12,6};
        const int k=species>=0 && species<12?species:p.kind;
        if(growing && minute%interval[k]==0 && (nutrients || minute%24==0)) {
            if(!p.shoots) p.shoots=1;
            growth=std::min(100,growth+1+int(p.kind==1 && growth<30));
            if(growth>=20*p.shoots && p.shoots<5) {
                ++p.shoots;increment(divisions);award(4);
            }
            if(nutrients && minute%3==0) --nutrients;
        }
        if(minute%30==0 && ((p.shade>6 && (daytime || !suitable)) || growth>78)) {
            growth=std::max(0,growth-(p.shade>6?3:1));
            p.shoots=std::min(int(p.shoots),(growth+19)/20);
            if(growth && map) map->shed(h,x);
            else h.bed[z].leaves=std::min(100,h.bed[z].leaves+int(growth>0));
        }
    }
    void cycle(Habitat& h,uint32_t minute,bool light,int residents,int debris,bool daytime=true,Deposits* map=nullptr,
               unsigned removed=0,unsigned shadow=0,int extraCanopy=0,const uint8_t* species=nullptr) {
        // Waste decomposes. A mature oxygenated filter converts some of the
        // soluble load to plant nutrients. Clogging reduces both flow and conversion.
        int flow=h.clog<45?3:h.clog<70?2:h.clog<90?1:0;
        int canopy=extraCanopy;
        for(auto b:h.bed) canopy+=b.plant;
        int photo=light?std::min(3,canopy/65):0;
        int demand=1+(residents>=4)+(debris>32)+(h.dissolved>55)+(!light && canopy>200);
        // Surface exchange grows with the oxygen deficit. No exchange
        // bonus when circulation has completely stopped.
        const int exchange=flow && h.oxygen<65?1+int(h.oxygen<40):0;
        h.oxygen=std::clamp(h.oxygen+flow+photo+exchange-demand,0,100);
        if(minute%10==0) {
            h.clog=std::min(100,h.clog+1+int(debris>10)+int(residents>=6));
            if(h.oxygen>40 && flow) biofilm=std::min(100,biofilm+1);
            else if(biofilm>12) --biofilm;
        }
        int load=(minute%8==0 && residents>0)+(debris>15 && minute%2==0)+(debris>55);
        h.dissolved=std::min(100,h.dissolved+load);
        // A mature filter can process more soluble waste when nutrients are
        // abundant. Low oxygen, a clogged intake or a young colony limits it.
        // Solid deposits still need to be collected or consumed by the helpers.
        const bool mature=flow>=2 && biofilm>=45 && h.oxygen>40;
        const int interval=mature && h.dissolved>=45?2:mature && h.dissolved>=32?4:12;
        if(minute%interval==0 && flow && biofilm>=30 && h.oxygen>28 && h.dissolved) {
            --h.dissolved;nutrients=std::min(100,nutrients+3);
        }
        if(minute%20==0 && h.level>60) --h.level;
        for(int z=0;z<3;++z) {
            auto& p=plants[z];auto& b=h.bed[z];p.sync(b.film);
            if(!(removed&(1<<z)))
                grow(h,p,b.plant,z,places[z].x,minute,light && !(shadow&(1<<z)),daytime,map,species?species[z]:-1);
            if(b.leaves && minute%45==0) {
                if(map) map->decompose(h,z);
                else {--b.leaves;b.dirt=std::min(100,b.dirt+3);}
                nutrients=std::min(100,nutrients+2);
            }
            if(light && minute%10==0) {
                p.spread(int(minute%4096)+z*7,std::min(100-b.film,1+(nutrients>55)+(h.dissolved>30)));
                b.film=p.cover();
            }
        }
        forage(h,0,minute);forage(h,1,minute);
        if(h.oxygen>=50 && h.dissolved<40 && debris<35 && h.water10>=200 && h.water10<=300 && residents)
            increment(stableMinutes);
        else stableMinutes=0;
        if(stableMinutes>=60) award(6);
        if(minute%1440==0) missions=0;
    }
};
// The V3 and V4 on-flash layout retains the original counter widths.
using LegacyEcosystem=AquariumEcology<uint16_t,uint8_t>;
using Ecosystem=AquariumEcology<uint32_t,uint32_t>;
}
