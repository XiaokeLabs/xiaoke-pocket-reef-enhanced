// SPDX-License-Identifier: MIT
// Actual layout flags come from the candidate metadata.
#include "screen.hpp"
#include "play.hpp"
#include <vector>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <string_view>
using namespace band;
// Read the egg pixels after all HUD, feedback and button passes. Check
// the physical circle as well as the rectangular controller memory.
static void verifyNursery(ControlMode controls,std::vector<Color>& pixels) {
    Tank t;
    assert(t.fishGroup(3));
    t.state.stock={};t.school={};t.setToyEnabled(false);
    t.lagoon.garden.kind.fill(Garden::empty);
    auto& s=t.lagoon.shoal;
    s.age={};s.lay(4);
    UI ui;ui.controls=controls;ui.notice="已投放一簇鱼卵";
    for(auto mode:{PrismView::Off,PrismView::Direct,PrismView::Reflected}) {
        if(controls.round && mode!=PrismView::Off) continue;
        for(int inset:{0,12,20}) {
            if(mode==PrismView::Off && inset) continue;
            ui.prismView={uint8_t(mode),uint8_t(inset),int8_t(inset),int8_t(-inset)};
            const auto v=ui.view();
            if(controls.touch) {
                ReefControls keys;
                const TankButton buttons[]={EnvironmentButton,CareButton,FeedButton,ToyButton};
                const Control commands[]={Control::Previous,Control::Menu,Control::Primary,Control::Next};
                for(int i=0;i<4;i++) {
                    const auto b=tankButton(buttons[i],v.margin(),controls.round);
                    assert(b.y>=209-bedLift(controls,inset,false) && b.y+b.h<=240-inset);
                    int x=b.x+b.w/2+v.dx,y=b.y+b.h/2+v.dy;
                    if(v.reflected()) y=239-y;
                    if(controls.round) assert(std::hypot(x-119.5,y-119.5)<119);
                    keys.pointer(Page::Tank,controls,false,x,y,0,true,v);
                    assert(keys.pointer(Page::Tank,controls,true,x,y,0,true,v).action==commands[i]);
                }
            }
            for(int px:{87,24,120,216}) for(int py:{199,162,202}) {
                const Scenery rock{uint8_t(px),uint8_t(py)};
                t.eco.places[3]=rock;
                // Keep the foreground shell and cleaners away. A rising
                // bubble may pass the eggs but never cover them permanently.
                t.care.shell=t.eco.cleaners[0].zone=t.eco.cleaners[1].zone=px<120?2:0;
                unsigned seen=0;
                const int lift=bedLift(controls,inset,mode!=PrismView::Off && !controls.touch);
                const int x=placeX(rock,inset,controls.round)+v.dx;
                const int y=std::min(194,py-5)-lift+v.dy;
                for(int phase=0;phase<4 && seen!=15;phase++) {
                    t.elapsed=phase*.9f;
                    frame(pixels.data(),t,{},{},ui,-1);
                    for(int dx:{-6,-2,2,6}) {
                        int row=v.reflected()?239-y:y;
                        assert(x+dx>=0 && x+dx<240 && row>=0 && row<240);
                        if(controls.round) assert(std::hypot(x+dx-119.5,row-119.5)<119);
                        if(pixels[row*240+x+dx]==prism::white) seen|=1u<<((dx+6)/4);
                    }
                }
                assert(seen==15);
            }
        }
    }
}
// Compare the full native label and value at their final positions. A
// cropped glyph or a shifted touch target should fail even on a round LCD.
static void verifyDanceRow(ControlMode controls,std::vector<Color>& pixels) {
    UI ui;ui.page=Page::Menu;ui.controls=controls;
    ui.row=menuCount(controls)-2;
    assert(menuAction(ui.row,controls)==autoDanceAction && menuAction(ui.row+1,controls)==10);
    Tank t;
    std::vector<Color> expected(pixels.size(),prism::selected);
    for(int inset:{0,12,20}) {
        if(controls.round && inset) continue;
        ui.prismView={PrismView::Reflected,uint8_t(inset),int8_t(inset),int8_t(-inset)};
        const auto v=ui.view();
        const auto hit=menuItem(ui.row%pageRows(controls),controls,inset);
        int x=hit.x+hit.w/2+v.dx,y=hit.y+hit.h/2+v.dy;
        if(v.reflected()) y=239-y;
        if(controls.touch) {
            ReefControls keys;
            keys.pointer(Page::Menu,controls,false,x,y,ui.row,true,v);
            const auto e=keys.pointer(Page::Menu,controls,true,x,y,ui.row,true,v);
            assert(e.action==Control::Primary && e.row==ui.row);
        }
        const int value=(controls.round || controls.touch)?127:inset?125:139;
        const int line=hit.y+(hit.h-16)/2;
        assert(hit.x+7+Art::textWidth("外部音乐起舞")<value);
        for(bool enabled:{false,true}) {
            t.setAutoDance(enabled);
            frame(pixels.data(),t,{},{},ui,-1);
            std::fill(expected.begin(),expected.end(),prism::selected);
            Art a(expected.data());
            a.text(hit.x+7,line,"外部音乐起舞",prism::white);
            a.text(value,line,enabled?"开启":"关闭",prism::lemon);
            for(int r=line;r<line+16;++r) for(int col=hit.x+7;col<value+27;++col) {
                const int px=col+v.dx,py=v.reflected()?239-r-v.dy:r+v.dy;
                assert(px>=0 && px<240 && py>=0 && py<240);
                if(controls.round) assert(std::hypot(px-119.5,py-119.5)<119);
                assert(pixels[py*240+px]==expected[r*240+col]);
            }
        }
    }
}
int main(int argc,char**argv){
    assert(argc>1);
    std::vector<Color> direct(240*240),flipped(240*240),strip(240*240);
    Tank tank;Climate c;UI u;NetworkView net;
    assert(std::string_view(play::apply(tank,"handword,53c,000080805001ffff02"))=="ok");
    assert(std::string_view(play::apply(tank,"draw,41,00808080ff0100ff05"))=="ok");
    assert(tank.admit(mantaKind));
    tank.eco.genes[1].shape=jellyKind;
    tank.state.stock[1].growth=tank.state.stock[7].growth=100;
    unsigned points=0,frames=0,round=0,scenes=0;
    for(int k=1;k<argc;k++) {
        u.controls=controlMode(std::atoi(argv[k]));
        if(u.controls.round)++round;
        verifyNursery(u.controls,direct);
        verifyDanceRow(u.controls,direct);
        for(bool neon:{false,true}) for(int inset=0;inset<=20;inset++) for(int corner=0;corner<(inset?5:1);corner++){
            tank.eco.setNeon(neon);
            auto dx=corner?int8_t((corner&1)?inset:-inset):int8_t(0);
            auto dy=corner?int8_t((corner&2)?inset:-inset):int8_t(0);
            u.prismView={PrismView::Direct,uint8_t(inset),dx,dy};
            assert(u.prismView.valid());
            if(u.controls.round) {assert(u.view().mode==0);if(inset)continue;}
            int pose=(inset*143+corner*33)%512;
            frame(direct.data(),tank,c,net,u,pose);
            u.prismView.mode=PrismView::Reflected;
            frame(flipped.data(),tank,c,net,u,pose);
            for(int y=0;y<240;y+=12)frame(strip.data()+240*y,tank,c,net,u,pose,y,12);
            assert(strip==flipped);
            const auto v=u.view();const int size=v.size();
            for(int y=0;y<240;y++)for(int x=0;x<240;x++){
                auto rawY=u.controls.round?y:239-y;
                assert(direct[y*240+x]==flipped[rawY*240+x]);
                const bool visible=(x>=v.left()&&x<v.left()+size&&y>=v.top()&&y<v.top()+size);
                int a=x,b=rawY;
                assert(v.touch(a,b)==visible);
                if(!visible)assert(direct[y*240+x]==0);
                else assert(a==x-v.dx && b==y-v.dy);
                ++points;
            }
            frames+=3;++scenes;
        }
    }
    std::puts("PASS nursery egg pixels, round aperture and touch hit boxes");
    std::printf("PASS layouts=%d round=%u scenarios=%u renders=%u coordinate-tests=%u\n",argc-1,round,scenes,frames,points);
}
