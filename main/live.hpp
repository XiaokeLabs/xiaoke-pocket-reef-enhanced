// SPDX-License-Identifier: MIT
#pragma once
#include "environment.hpp"
#include "controls.hpp"

namespace band {
struct UI {
    Page page=Page::Tank;
    int row=0,menuRow=0;
    // Shared across HTTP requests, never persisted or tied to a fish slot.
    struct Receipt { uint64_t id=0; uint8_t song=0; };
    std::array<Receipt,16> receipts{};
    uint32_t nextReceipt=0;
    bool keyActive=false;
    int seed=0,zone=1,seat=-1,picture=-1;
    uint32_t selectedRoster=0;
    bool pickingPicture=false;
    int confirmRow=-1;
    uint16_t outgoingId=0;
    void clearChoice() {
        seat=picture=confirmRow=-1;
        selectedRoster=outgoingId=0;
        pickingPicture=false;
    }
    bool confirmHunt=false;
    const char* notice=nullptr;
    bool micReady=false,soundOn=true;
    int volume=defaultVolume;
    ControlMode controls{};
    PrismView prismView{};
    Calibration calibration{};
    // An inset menu fills the whole visible aperture. Calibration keeps
    // the live aquarium behind the adjustment box.
    bool coversTank() const {
        return page!=Page::Tank && page!=Page::Prism && view().margin()>0;
    }
    bool fullHeight() const {
        return page==Page::Tank && view().mode!=PrismView::Off && !controls.touch;
    }
    PrismView view() const {
        if(controls.round) return {};
        return page==Page::Prism?calibration.draft:prismView;
    }
};

inline const char* performanceName(const Tank& t) {
    return t.farewell.active()?"送别小鱼":"随乐起舞";
}
inline const char* tankStatus(const Tank& tank,const Climate& c,int dance) {
    if(tank.job.action!=Action::Idle) return actionName(tank.job.action);
    if(!tank.count(Life::Fish) && !tank.count(Life::Egg)) return "等待接鱼";
    if(tank.care.water10<150) return "缸温偏低";
    if(tank.care.water10>330) return "缸温偏高";
    if(tank.care.oxygen<28) return "溶氧不足";
    if(tank.state.waste>=65) return "需要清缸";
    if(!tank.lit(c) && tank.day(c)) return "光照不足";
    if(dance>=0) return performanceName(tank);
    return tank.care.automatic?"自动照料":"手动照料";
}

// Transient playback state belongs to the game loop, never to the save file.
struct SoundLog {
    struct Entry { uint64_t at; Sound sound; };
    std::array<Entry,8> events{};
    uint32_t sequence=0;
    void add(uint64_t now,Sound sound) {
        if(sound!=Sound::Silent) events[sequence++%events.size()]={now,sound};
    }
};
struct Live {
    UI& ui;
    const NetworkView& net;
    const Climate& climate;
    const SoundLog& audio;
    uint64_t now;
    int externalPose;
    bool (*selectCity)(int);
    bool followingMusic(const Tank& t) const {return t.autoDanceEnabled() && externalPose>=0;}
    int pose(const Tank& t) const {
        if(t.farewell.active()) return t.farewell.pose();
        return followingMusic(t)?externalPose:t.showTicks?int((now%960)*512/960):-1;
    }
    int gain(const Tank& t) const {
        return !ui.soundOn || followingMusic(t)?0:
               (!t.day(climate) || t.care.rest)?std::min(1,ui.volume):ui.volume;
    }
};
bool pollPlay(Tank& tank,Live& live);
}
