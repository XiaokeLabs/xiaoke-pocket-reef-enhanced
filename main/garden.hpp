// SPDX-License-Identifier: MIT
#pragma once
#include "ecosystem.hpp"

namespace band {
// The arc narrows near the gravel. Project anchors, never the sprites.
// Attached plants, shears, egg clusters and visiting fry share the rock.
inline int placeX(const Scenery& item,int margin,bool round=false) {
    const int half=round?62:96-margin;
    return 120+(int(item.x)-120)*half/96;
}
// The first three beds retain their v5 storage. A slot identifies a root,
// never a glass tile. Only its world position decides where leaves land.
struct Garden {
    static constexpr int capacity=5, species=12, empty=255;
    struct Extra { Scenery place{}; Patch patch{}; uint8_t growth=0; };
    std::array<Extra,2> extra{};
    std::array<uint8_t,capacity> kind{{0,1,2,empty,empty}};
    uint8_t flowers=0;
    // Formerly two bytes of padding before revision, also in v7/v8 saves.
    // Recognize only an explicit opt-out. Leave the farewell marker intact.
    uint16_t externalDanceSetting=0;
    uint32_t revision=1;
    static int profile(int k) {
        constexpr int forms[]={0,1,2,0,0,1,1,0,0,1,1,0};
        return k>=0 && k<species?forms[k]:0;
    }
    static bool attached(int k) {return k==4 || k==11;}
    static bool floating(int k) {return k==8 || k==9;}
    static bool low(int k) {return k==3 || attached(k);}
    static bool cutting(int k) {return k==0 || k==1 || k==6 || k==7;}
    static int height(int k,int growth) {
        if(low(k)) return 4+growth/7;
        if(floating(k)) return 6+growth/9;
        const int form=profile(k);
        return 10+growth*(form==2?9:form==1?7:6)/10;
    }
    bool valid() const {
        for(auto k:kind) if(k>=species && k!=empty) return false;
        for(auto& x:extra) if(!x.place.valid() || x.patch.kind>2 || x.patch.shoots>5 || x.growth>100) return false;
        return true;
    }
};

static_assert(offsetof(Garden,externalDanceSetting)==42 && offsetof(Garden,revision)==44 && sizeof(Garden)==48);

struct Shoal {
    // 0 vacant, 1..10 egg, 11..70 growing, 71 adult. Game minutes.
    static constexpr uint8_t adult=71;
    std::array<uint8_t,12> age{};
    uint8_t enabled=0,mode=0,legacyProtection=0,energy=65,plankton=6;
    // These three bytes used to be cleared ABI padding. No new NVS key.
    uint8_t seedTag=0;
    uint16_t brood=0,meal=0,stream=0;
    uint16_t streamId() const {return seedTag==0xb7?stream:0;}
    void seedOnce(uint32_t entropy) {
        if(!streamId()) {stream=1+mix(entropy)%65535u;seedTag=0xb7;}
    }
    uint32_t clock=0,caught=0,hatched=0,admitted=0,escaped=0;
    // Retain the old timestamp encoding for history only. No quota or lock.
    struct Catch {uint32_t until=0;uint16_t hunter=0;};
    Catch lastCatch{};
    // The second catch slot now stores the cave breeding pair's single
    // clutch. A zero expiry keeps this slot inactive on legacy readers.
    struct Nursery {
        static constexpr uint16_t marker=0x4e52;
        uint32_t retiredExpiry=0;
        uint16_t tag=marker;
        uint8_t wait=0,supplied=0;
        bool current() const {return !retiredExpiry && tag==marker;}
    } nursery{};
    static_assert(sizeof(Nursery)==sizeof(Catch));
    static constexpr int broodMinutes=30;
    // Existing saves may still have part of a 45-minute refill remaining.
    static constexpr int maxSavedWait=45;
    void restoreNursery() {if(!nursery.current()) nursery={};}
    int occupied() const {return std::count_if(age.begin(),age.end(),[](int a){return a>0;});}
    int fish() const {return std::count_if(age.begin(),age.end(),[](int a){return a>10;});}
    int parents() const {return std::count(age.begin(),age.end(),adult);}
    bool valid() const {
        return enabled<=1 && mode<=2 && (enabled || !mode) && legacyProtection<=1 && energy<=100 &&
            plankton<=12 && brood<=90 && meal<=90 &&
            (!nursery.current() || (nursery.wait<=maxSavedWait && nursery.supplied<=1)) &&
            std::all_of(age.begin(),age.end(),[](int a){return a<=adult;});
    }
    void seed(int number) {
        for(auto& a:age) if(!a && number>0) {a=adult;--number;Ecosystem::increment(admitted);}
    }
    int eggs() const {return occupied()-fish();}
    int hatchMinutes() const {
        int oldest=0;
        for(auto a:age) if(a<=10) oldest=std::max(oldest,int(a));
        return oldest?11-oldest:0;
    }
    void lay(int count) {
        for(auto& a:age) if(!a && count>0) {a=1;--count;}
    }
    static constexpr int clutchSize=4;
    bool canRelease() const {
        return enabled && !nursery.wait && !eggs() && fish()+clutchSize<=int(age.size());
    }
    void releaseClutch() {
        if(!canRelease()) return;
        lay(clutchSize);
        nursery.wait=broodMinutes;
        nursery.supplied=1;
    }
    void ensureClutch() {
        // A single stock is shared by manual release and natural recovery.
        // Start incubation while up to four fish are still swimming.
        // They remain huntable through the entire ten-minute incubation.
        if(enabled && mode==2 && occupied()<=clutchSize) releaseClutch();
    }
    static uint32_t mix(uint32_t key) {
        return Disposition::mix(key);
    }
    // One independent roll per enabled game second, keyed to identity and
    // the saved clock so neither frame rate nor a reconnect can reroll it.
    static constexpr uint32_t huntPerMillion(int fullness) {
        return fullness>=100?0u:36u*(100-fullness);
    }
    static uint32_t huntingOdds(int fullness,unsigned drive) {
        // Scale the hunger baseline in parts per million. Even the
        // timidest eligible adult at 99 fullness retains a nonzero roll.
        return (huntPerMillion(fullness)*drive+50)/100;
    }
    static unsigned playOdds(const Disposition& p,int fullness,int stress) {
        // A calm, curious swimmer plays more. Hunger diverts attention.
        return unsigned(std::max(80,180+4*p.curious+2*p.energy+2*fullness-4*stress));
    }
    bool seeksPrey(uint16_t id,int fullness,unsigned drive=100,unsigned play=550) const {
        const uint32_t chance=mode==1?play:huntingOdds(fullness,drive);
        return id && mix(clock^id*0x9e3779b9u^streamId()*0x27d4eb2du)%1000000u<chance;
    }
    bool slipsAway(int slot,uint16_t hunter,int adjustment=0) const {
        const auto a=age[slot];
        if(a<=10 || a==adult) return false;
        const unsigned chance=unsigned(std::clamp((a<31?80:50)+adjustment,5,95));
        return mix(clock^hunter*0x85ebca6bu^uint32_t(slot+1)*0xc2b2ae35u^streamId()*0x27d4eb2du)%100<chance;
    }
    void capture(int slot,uint16_t hunter) {
        age[slot]=0;
        lastCatch={clock+86400,hunter};
        Ecosystem::increment(caught);
        ensureClutch();
    }
};
static_assert(offsetof(Shoal,brood)==18 && offsetof(Shoal,clock)==24 && sizeof(Shoal)==60);
struct Lagoon {
    uint32_t signature=0x52454637;
    Garden garden{};
    Shoal shoal{};
    uint8_t diet=0;
    // These three bytes were tail padding in the original lagoon. Only an
    // explicit opt-out marker is meaningful, including on legacy raw saves.
    static constexpr std::array<char,3> muted{{'o','f','f'}};
    std::array<char,3> farewellSetting{};
    bool farewellMusic() const {return farewellSetting!=muted;}
    void setFarewellMusic(bool on) {farewellSetting=on?std::array<char,3>{}:muted;}
    bool valid() const {return signature==0x52454637 && garden.valid() && shoal.valid() && diet<3;}
};
static_assert(sizeof(Lagoon)==sizeof(uint32_t)+sizeof(Garden)+sizeof(Shoal)+4);
static_assert(sizeof(Lagoon)<=144);
}
