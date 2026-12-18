// SPDX-License-Identifier: MIT
#include "button_input.hpp"
#include "boards/game_board.hpp"
#include <cassert>
#include <cstdio>

using namespace band;
struct Pins {int primary,up,down,back,exit,primary_alias;};
struct Adapter {const char* name;Pins pins;};
struct Layout {uint8_t flags;};
struct Hardware {Pins keys;Layout layout;};
namespace reef_board {
Hardware hw;
const Hardware& hardware() {return hw;}
}
int contact=-1,extra=-1,restarts=0;
bool held(int pin) {return pin>=0 && (contact==pin || extra==pin);}
void* pointer=nullptr;
void esp_restart() {++restarts;}
GameBoard::~GameBoard()=default;
#include "boot_matrix.inc"

// Replay physical contacts at the firmware sample rate, independently of the LCD.
unsigned navigationTrials=0;
void testNavigation(const GameBoard& board,const Pins& k,int pin,const ControlMode& mode) {
    for(Page page:{Page::Menu,Page::Habitat,Page::Prism,Page::Climate,Page::Setup,Page::Play}) {
        const bool cycle=mode.oneButton() && (page==Page::Menu || page==Page::Habitat || page==Page::Prism);
        for(int taps=1;taps<=(cycle?3:2);++taps) for(unsigned redraw:{34,80,160}) {
            ButtonInput input;
            input.focus(page,false);
            unsigned count=0;
            bool active=false;
            for(unsigned ms=0;ms<=1000;ms+=2) {
                contact=(ms/90<unsigned(taps) && ms%90>=20 && ms%90<44)?pin:-1;
                input.sample(board.keys(),mode,uint32_t(ms-120));
                if(ms%redraw) continue;
                const auto action=input.take(mode,{},0,{},active).action;
                if(action==Control::None) continue;
                const Control first=cycle || mode.boot==BootRole::Down?Control::Next:
                    mode.boot==BootRole::Up?Control::Previous:mode.boot==BootRole::Back?Control::Back:Control::Primary;
                const auto expected=taps==1?first:cycle && taps==2?Control::Primary:Control::Back;
                assert(action==expected && ++count==1);
                if(taps==1 || (cycle && taps==2)) assert(ms>=54+90*(taps-1)+350u);
            }
            assert(count==1 && !active);
            ++navigationTrials;
        }
    }
    for(int direction:{k.up,k.down}) {
        if(direction<0 || direction==k.exit) continue;
        for(Page page:{Page::Menu,Page::Habitat,Page::Prism}) {
            ButtonInput input;
            input.focus(page,false);
            bool active=false;
            for(unsigned ms=0;ms<1200;ms+=2) {
                contact=ms>=20 && ms<930?direction:-1;
                input.sample(board.keys(),mode,ms);
                const auto e=input.take(mode,{},0,{},active).action;
                const bool step=ms==30 || (ms>=450 && ms<=890 && (ms-450)%110==0);
                assert(e==(step?(direction==k.up?Control::Previous:Control::Next):Control::None));
                input.focus(page,step);
            }
        }
    }
    // Carried BOOT at startup, bounce, and two different BOOT contacts.
    for(int scenario=0;scenario<4;++scenario) {
        ButtonInput input;
        input.focus(Page::Menu,false);
        bool active=false;
        for(unsigned ms=0;ms<4700;ms+=2) {
            contact=extra=-1;
            if(scenario==0 && ms<3300) contact=pin;
            if(scenario==1 && ms>=20 && ms<28) contact=pin;
            if(k.primary_alias>=0) {
                if(scenario==2 && ms>=20 && ms<50) contact=k.exit;
                if(scenario==2 && ms>=100 && ms<130) contact=k.primary_alias;
                if(scenario==3 && ms>=20 && ms<2150) contact=k.exit;
                if(scenario==3 && ms>=2000 && ms<4100) extra=k.primary_alias;
            }
            input.sample(board.keys(),mode,ms);
            assert(input.take(mode,{},0,{},active).action==Control::None);
        }
    }
}

void testQueue() {
    const auto mode=controlMode(UpKey|DownKey|TouchPanel);
    bool active=false;
    // Late callback on the first edge beyond the click window.
    ReefControls delayed;
    auto sample=[&](bool boot,unsigned t) {
        return delayed.buttons(Page::Menu,mode,boot,false,false,false,boot,t).action;
    };
    for(unsigned t=0;t<100;t+=2) assert(sample(t<30,t)==Control::None);
    assert(sample(true,420)==Control::Primary);
    assert(sample(true,430)==Control::None);
    assert(sample(false,460)==Control::None);
    assert(sample(false,470)==Control::None);
    assert(sample(false,820)==Control::Primary);

    ButtonInput input;
    input.focus(Page::Menu,false);
    for(unsigned t=0;t<260;t+=2) {
        const bool boot=(t>=80 && t<104) || (t>=170 && t<194);
        input.sample({boot,false,t>=20 && t<44,false,boot},mode,t);
    }
    assert(input.take(mode,{},0,{},active).action==Control::Back);
    input.focus(Page::Tank,false);
    assert(input.take(mode,{},0,{},active).action==Control::None && !active);

    // Do not repeat a touch when its target changes beneath the finger.
    const auto care=tankButton(CareButton,0,mode.round);
    GameTouch finger{care.x+5,care.y+5,true,true};
    assert(input.take(mode,finger,0,{},active).action==Control::Menu);
    input.focus(Page::Menu,false);
    finger.x=MenuBack.x+5;finger.y=MenuBack.y+5;
    assert(input.take(mode,finger,0,{},active).action==Control::None);
    input.take(mode,{0,0,false,true},0,{},active);
    assert(input.take(mode,finger,0,{},active).action==Control::Back);

    // A first tap can never activate a different row after navigation.
    for(unsigned t=0;t<650;t+=2) {
        const bool boot=t<30;
        input.sample({boot,false,t>=80 && t<110,false,boot},mode,260+t);
        const auto e=input.take(mode,{},0,{},active);
        assert(e.action==(t==90?Control::Next:Control::None));
        input.focus(Page::Menu,t==90);
    }
    // A flooded queue cannot turn into a stale confirmation. Release re-arms it.
    for(unsigned t=0;t<2000;t+=2)
        input.sample({false,false,t<1900,false,false},mode,1000+t);
    assert(input.take(mode,{},0,{},active).action==Control::None);
    for(unsigned t=0;t<3100;t+=2) {
        const bool boot=t>=40 && t<3040;
        input.sample({boot,false,t<20,false,boot},mode,3000+t);
    }
    assert(input.take(mode,{},0,{},active).action==Control::Restart);
}
// Edge-to-edge hold time must survive a missed timer callback, wraparound
// and a slow frame. The last release must not also cycle a toy.
void testVolumeRelease() {
    const auto mode=controlMode(UpKey|DownKey);
    unsigned cases=0;
    for(bool lower:{false,true}) for(unsigned start:{0u,0xfffffe00u})
    for(unsigned duration=770;duration<=850;duration+=2) for(bool delayed:{false,true}) {
        ButtonInput input;
        bool active=false;
        for(unsigned t=0;t<1000;t+=2) {
            if(delayed && t>760 && t<duration+30) continue;
            bool held=t>=30 && t<duration+30;
            input.sample({false,held && !lower,held && lower,false,false},mode,start+t);
        }
        auto action=input.take(mode,{},0,{},active).action;
        assert(action==(duration<800?(lower?Control::Next:Control::Previous):
                                     (lower?Control::Quieter:Control::Louder)));
        assert(input.take(mode,{},0,{},active).action==Control::None);
        ++cases;
    }
    for(bool lower:{false,true}) for(unsigned end:{910,960,990}) {
        ButtonInput input;
        bool active=false;
        for(unsigned t=0;t<1200;t+=2) {
            const bool first=t>=30 && t<960,second=t>=870 && t<end;
            input.sample({false,lower?second:first,lower?first:second,false,false},mode,t);
        }
        assert(input.take(mode,{},0,{},active).action==(lower?Control::Quieter:Control::Louder));
        assert(input.take(mode,{},0,{},active).action==Control::None);
        for(unsigned t=1200;t<1300;t+=2) input.sample({false,false,t<1230,false,false},mode,t);
        assert(input.take(mode,{},0,{},active).action==Control::Next);
        ++cases;
    }
    std::printf("PASS volume release boundary and overlapping keys cases=%u\n",cases);
}

int main() {
    testVolumeRelease();
    testQueue();
    const GameBoard board;
    constexpr Page pages[]={Page::Tank,Page::Menu,Page::Climate,Page::Setup,Page::Prism,Page::Play,Page::Habitat};
    unsigned paths=0,trials=0;
    for(const auto& adapter:adapters) {
        const auto& k=adapter.pins;
        reef_board::hw={k,{uint8_t((k.up>=0?UpKey:0)|(k.down>=0?DownKey:0)|
                                    (k.back>=0?BackKey:0)|TouchPanel)}};
        for(int pin:{k.exit,k.primary_alias}) {
            if(pin<0) continue;
            ++paths;
            for(bool touch:{false,true}) {
                pointer=touch?&contact:nullptr;
                const auto mode=board.controls();
                testNavigation(board,k,pin,mode);
                for(unsigned day=0;day<3650;++day) {
                    ReefControls input;
                    const Page page=pages[day%7];
                    const uint32_t start=uint32_t(86400000ULL*day-1500);
                    const uint32_t durations[]={800,801,1500,2999,3000,3001,3100,12000};
                    const uint32_t duration=durations[day%8];
                    const int previous=restarts;
                    auto sample=[&](uint32_t elapsed,bool pressed,bool overlap=false) {
                        contact=pressed?pin:-1;
                        extra=overlap?(k.up>=0?k.up:k.primary):-1;
                        const auto keys=board.keys();
                        assert(keys.exit==pressed);
                        const auto event=input.buttons(page,mode,keys.primary,keys.up,keys.down,keys.back,keys.exit,start+elapsed,keys.source);
                        dispatch(event);
                        return event.action;
                    };
                    assert(sample(0,true)==Control::None);
                    assert(sample(30,true)==Control::None);
                    for(uint32_t t=65;t<duration;t+=33) {
                        assert(sample(t,true,day%3==0)==Control::None);
                        auto tap=input.pointer(page,mode,t%2,135,190,0);
                        assert(tap.action==Control::None && tap.row<0);
                    }
                    assert(sample(duration,false)==Control::None);
                    assert(sample(duration+9,false)==Control::None);
                    assert(sample(duration+10,false)==(duration>=3000?Control::Restart:Control::None));
                    assert(sample(duration+600,false)==Control::None);
                    assert(restarts==previous+(duration>=3000));
                    ++trials;
                }
                // A short press must still perform exactly one action on the shared pin.
                ReefControls input;
                int actions=0;
                for(int t=0;t<=600;t+=10) {
                    contact=t<100?pin:-1;
                    const auto keys=board.keys();
                    auto action=input.buttons(Page::Tank,mode,keys.primary,keys.up,keys.down,keys.back,keys.exit,t,keys.source).action;
                    if(action==Control::None) continue;
                    ++actions;
                    assert(action==(k.exit==k.primary?Control::Primary:k.exit==k.back?Control::Menu:
                                   k.exit==k.down?Control::Next:Control::Previous));
                }
                assert(actions==1);
            }
            std::printf("PASS %s BOOT gpio=%d\n",adapter.name,pin);
        }
    }
    std::printf("PASS navigation trials=%u with 24ms taps, repeat, startup, bounce and alias checks\n",navigationTrials);
    std::printf("PASS BOOT boards=%u paths=%u trials=%u restarts=%d\n",boardCount,paths,trials,restarts);
}
