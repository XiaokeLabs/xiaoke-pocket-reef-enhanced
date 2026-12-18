// SPDX-License-Identifier: MIT
#include "play.hpp"
#include "screen.hpp"
#include <array>
#include <cassert>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <set>
#include <string>
#include <vector>
using namespace band;
static void command(Tank& t,std::string_view in,std::string_view expected="ok") {
    const auto r=std::string_view(play::apply(t,in));
    if(r!=expected) {
        std::fprintf(stderr,"unexpected %.*s -> %.*s\n",int(in.size()),in.data(),int(r.size()),r.data());
        std::abort();
    }
}
static void conflicts() {
    // Repeat all orderings with different application clock origins. An event
    // is sent only once per ordering. Malformed inputs are tested separately.
    std::array<int,5> events{0,1,2,3,4};
    unsigned permutations=0,frames=0,withRest=0;
    do {
        for(auto start:{0ULL,4294967168ULL,315359999872ULL}) for(int ext:{-1,400}) {
            UI ui;Climate c;NetworkView net;SoundLog sound;
            Live live{ui,net,c,sound,start,ext,nullptr};
            Tank t;t.setAuto(false);t.state.stock[0].fullness=32;t.care.fish[0].stress=82;
            char reply[play::replyLimit];
            auto sample=[&](){
                assert(t.sane(cityCount+1,t.album));
                assert(play::describe(t,reply,sizeof(reply),&live));
                assert(std::strstr(reply,("\"ms\":"+std::to_string(live.now)+",").c_str()));
                assert(ext<0||live.gain(t)==0);
                ++frames;
            };
            const bool restFirst=events[0]==4;
            for(int e:events) {
                switch(e) {
                case 0: command(t,"knock,109",t.care.rest?"wait":"ok");break;
                case 1: command(t,"feed,120",t.job.action==Action::Idle?"ok":"wait");break;
                case 2: command(t,"toy,2");break;
                case 3: command(t,"song,1");break;
                case 4:
                    if(t.job.action==Action::Idle) {
                        assert(t.start(Action::Settle,0));
                        for(int i=0;i<80;i++) {t.advance(.125f,c);live.now+=125;}
                        assert(t.care.rest>0);
                        ++withRest;
                    } else assert(!t.start(Action::Settle,0));
                    break;
                }
                t.advance(.05f,c);live.now+=50;
                sample();
            }
            for(int i=0;i<250;i++){t.advance(.1f,c);live.now+=100;}
            assert(!t.startled && !t.showTicks && t.state.toy==2 && t.job.action==Action::Idle);
            assert(!restFirst || t.care.rest>0);
            sample();++permutations;
        }
    } while(std::next_permutation(events.begin(),events.end()));
    assert(permutations==720 && withRest>0);
    std::printf("PASS ordering runs=%u reports=%u settled=%u\n",permutations,frames,withRest);
}

static void textAndFish() {
    // Compare two seeded tanks differing only by the presence of text.
    // Check the whole motion trace and play targets, not just the last frame.
    unsigned ticks=0,differ=0,playFrames=0;
    for(int size=0;size<6;++size) {
        Tank plain;plain.fishGroup(2);plain.setAuto(false);
        plain.elapsed=47*size;
        Tank letters=plain;
        command(letters,"word,012000101,42,c0");
        command(letters,"handword,"+std::to_string(size)+"3c,000080ffff02");
        command(letters,"handword,13c,108080ffff02");
        for(int i=0;i<18000;i++) {
            if(i==9000) command(letters,"unword,00000002");
            if(i==9100) command(letters,"handword,53c,008080ffff02");
            if(i==12000) {plain.changeToy();letters.changeToy();}
            if(i==13000) {plain.splash();letters.splash();}
            plain.advance(.05f,{});letters.advance(.05f,{});
            for(int j=0;j<8;j++) {
                auto& a=plain.motion[j];auto& b=letters.motion[j];
                if(a.x!=b.x||a.y!=b.y||a.vx!=b.vx||a.vy!=b.vy||
                   plain.activity[j]!=letters.activity[j]) ++differ;
                playFrames+=letters.activity[j]==Activity::Play;
            }
            assert(letters.floatingText.valid() && plain.count(Life::Fish)==letters.count(Life::Fish));
            ++ticks;
        }
    }
    assert(playFrames && differ);
    std::printf("PASS text-play frame_pairs=%u normal_play_frames=%u different_fish_samples=%u\n",ticks,playFrames,differ);
    using Pix=std::array<Color,240*240>;
    auto normalize=[](const Pix& img) {
        int x0=240,y0=240;
        for(int i=0;i<240*240;i++)if(img[i]) {x0=std::min(x0,i%240);y0=std::min(y0,i/240);}
        assert(x0<240 && y0<240);
        std::vector<unsigned> support;
        for(int i=0;i<240*240;i++)if(img[i])support.push_back(i-y0*240-x0);
        return support;
    };
    Tank t;command(t,"draw,41,000080805001fff802");
    Pix p{};
    std::set<std::vector<unsigned>> fish,typed;
    int sameStroke=0;
    Tank word,letter;command(word,"word,012000804,42,ff00ff00ff00ff00");
    command(letter,"handword,53c,000080805001ffff02");
    for(int k=0;k<64;k++) {
        Art a(p.data());Swimmer pose{120,110,1};pose.finPhase=6.2831853f*k/64.f;
        p.fill(0);drawingFish(a,pose,t.album.drawings[0],100);
        fish.insert(normalize(p));
        p.fill(0);word.elapsed=20.f*k/64;
        floatingWords(a,word,0,0);typed.insert(normalize(p));
        // Subpixel rasterization can vary even when the stroke geometry is rigid.
        p.fill(0);letter.elapsed=word.elapsed;
        floatingWords(a,letter,0,0);
        Pix reference{};Art ref(reference.data());
        const auto& w=letter.floatingText.items[0];
        const auto center=textPosition(w,0,letter.elapsed);
        float lastX=0,lastY=0;
        for(unsigned j=0;j<w.pointCount();++j){
            const auto v=w.point(j);
            const float x=center.x+(v.x/255.f-.5f)*(w.width-2);
            const float y=center.y+(v.y/255.f-.5f)*(w.height-2);
            if(v.ink&128) {lastX=x;lastY=y;}
            ref.line(lastX,lastY,x,y,drawingInks[v.ink&7],1.8f);lastX=x;lastY=y;
        }
        sameStroke+=p==reference;
    }
    assert(fish.size()>1 && typed.size()>1 && sameStroke<64);
    std::printf("PASS silhouette samples=64 fish_variants=%zu typed_variants=%zu handwriting_rigid_match=%d\n",
                fish.size(),typed.size(),sameStroke);
}

static void intervention() {
    // Cold plus low oxygen at different points in manual maintenance.
    unsigned cases=0,airFirst=0,offHeld=0,restored=0,below22=0,stillCold=0;
    for(auto cmd:{"sweep,12","sweep,9","sweep,14","feed,151"})for(int delay:{2,11,25,51,75,101,139}) {
        Tank t;t.patrol=230;t.state.stock[0].fullness=38;
        for(int z=0;z<3;z++){
            t.care.bed[z].film=48;
            for(int i=0;i<5;i++){
                t.addDirt(24+z*80+i*4,2);
                t.deposits.shed(t.care,24+z*80+i*4);
            }
        }
        t.restorePositions();command(t,cmd);
        for(int i=0;i<delay;i++) t.advance(.1f,{});
        assert(t.job.action!=Action::Idle);
        t.care.oxygen=12;t.care.water10=159;
        for(int mode=0;mode<3;mode++){
            Tank trial=t;
            if(mode==1)command(trial,"auto,0");
            if(mode==2) {
                trial=Tank{};static_cast<Snapshot&>(trial)=static_cast<const Snapshot&>(t);
                trial.album=t.album;trial.floatingText=t.floatingText;trial.restorePositions();
                assert(trial.job.action==Action::Idle);
                ++restored;
            }
            int air=-1,heat=-1;
            for(int k=0;k<750;k++) {
                if(mode==1&&k==300) {
                    assert(air<0 && heat<0);
                    ++offHeld;command(trial,"auto,1");
                }
                trial.advance(.1f,{});
                if(air<0&&trial.job.action==Action::Air)air=k;
                if(heat<0&&trial.job.action==Action::Heat)heat=k;
            }
            if(air>=0 && air<heat) ++airFirst;
            assert(air>=0 && heat>air && trial.care.oxygen>=60 && trial.care.water10>=170);
            below22+=trial.care.water10<220;
            for(int k=750;k<3000;k++)trial.advance(.1f,{});
            stillCold+=trial.care.water10<220;
            ++cases;
        }
    }
    assert(airFirst==cases && stillCold==0);
    std::printf("PASS priority-resume cases=%u air-before-heat=%u off-held=%u snapshot-reload=%u below22-at75s=%u below22-at300s=%u\n",cases,airFirst,offHeld,restored,below22,stillCold);
}
int main(){setbuf(stdout,nullptr);conflicts();intervention();textAndFish();}
