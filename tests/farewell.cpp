// SPDX-License-Identifier: MIT
#include "play.hpp"
#include "rhythm.hpp"
#include <cassert>
#include <cstdio>
#include <string>
using namespace band;

// Use the same prey validation and lip closure as a normal frame.
static void approach(Tank& t) {
    t.setAuto(false);
    t.fishGroup(3);
    auto& fish=t.state.stock[0];
    fish.growth=100;fish.fullness=34;fish.digestion=0;
    t.hunts[0]={1,t.eco.genes[0].id};
    t.motion[0]={75,118,1};t.school[1]={97,118,1};
    assert(t.targetValid(0));
    t.mouthContact(0);
    assert(t.hunts[0].intake && !t.farewell.active());
}
static void outcomes() {
    for(int which=0;which<6;++which) {
        Tank t;approach(t);
        if(which==0) t.fishGroup(2);
        if(which==1) t.care.oxygen=12;
        if(which==2) t.splash();
        if(which==3) t.school[1]={87,190,1};
        if(which==4) t.state.stock[0].fullness=100;
        if(which==5) t.lagoon.shoal.age[1]=5;
        t.mouthContact(1);
        assert(!t.farewell.active() && !t.lagoon.shoal.caught && farewellPosition(t)<0);
    }
    Tank t;approach(t);
    t.school[2]={112,118,1};t.school[3]={218,150,-1};
    t.mouthContact(Tank::gulpSeconds);
    Tank baseline=t;baseline.farewell={};
    for(int i=0;i<12;++i) {t.advance(1.f/32,{});baseline.advance(1.f/32,{});}
    assert(t.school[2].x>baseline.school[2].x+2 && t.school[3].x==baseline.school[3].x);
    assert(t.lagoon.shoal.fish()==7 && t.lagoon.shoal.caught==1);
    std::puts("PASS aborted strikes, nearby scatter and distant swimmers");
}
static void switchDuringCatch() {
    Tank t;UI ui;NetworkView net;Climate climate;SoundLog log;
    Live live{ui,net,climate,log,0,-1,nullptr};
    auto send=[&](const char* cmd) {return std::string_view(play::dispatch(t,cmd,&live));};
    approach(t);t.mouthContact(Tank::gulpSeconds);
    t.farewell.start(1,108,118,true);
    t.advance(.25f,climate);
    assert(t.farewell.pending==1 && farewellPosition(t)==10 && live.pose(t)>=0);
    assert(send("farewell,0")=="ok" && play::needsSave("farewell,0","ok"));
    assert(!t.lagoon.farewellMusic() && ui.soundOn && t.lagoon.shoal.mode==2);
    assert(!t.farewell.active() && !t.farewell.pending && t.farewell.scattering());
    assert(farewellPosition(t)<0 && live.pose(t)<0 && t.lagoon.shoal.caught==1);
    assert(send("farewell,1")=="ok" && !t.farewell.active());
    for(int i=0;i<8;++i) t.advance(.25f,climate);
    assert(!t.farewell.scattering() && live.pose(t)<0);
    assert(t.enqueue(0) && t.enqueue(1));
    t.lagoon.shoal.age[1]=Shoal::adult;
    approach(t);t.mouthContact(Tank::gulpSeconds);
    assert(t.farewell.active() && t.lagoon.shoal.caught==2);
    assert(send("farewell,0")=="ok" && !t.farewell.active());
    for(int i=0;i<8;++i) t.advance(.25f,climate);
    assert(t.showTicks==10 && t.queued==2 && live.pose(t)>=0 && farewellPosition(t)<0);
    std::puts("PASS cancel current and queued farewells, preserve school, resume song and honour next catch");
}
static void externalDanceOnly() {
    Tank t;UI ui;NetworkView net;Climate climate;SoundLog log;
    ui.micReady=true;
    Live live{ui,net,climate,log,0,172,nullptr};
    auto send=[&](const char* cmd) {
        auto result=std::string_view(play::dispatch(t,cmd,&live));
        t.musicPaused=live.followingMusic(t);
        return result;
    };
    auto volume=ui.volume;
    assert(t.autoDanceEnabled() && live.pose(t)==172 && !live.gain(t));
    assert(send("autoDance,")=="invalid" && send("autoDance,2")=="invalid");
    assert(send("autoDance,-1")=="invalid" && t.autoDanceEnabled());
    assert(send("autoDance,0")=="ok" && play::needsSave("autoDance,0","ok"));
    assert(send("autoDance,0")=="ok" && !t.autoDanceEnabled());
    assert(live.pose(t)<0 && live.gain(t)>0 && !t.musicPaused && ui.micReady);
    assert(t.enqueue(0) && t.enqueue(1) && live.pose(t)==0);
    for(int i=0;i<4;++i) t.advance(.25f,climate);
    assert(t.showTicks==11 && t.queued==2);
    assert(send("autoDance,1")=="ok" && live.pose(t)==172 && t.musicPaused);
    for(int i=0;i<4;++i) t.advance(.25f,climate);
    assert(t.showTicks==11 && t.queued==2 && !live.gain(t));
    assert(send("autoDance,0")=="ok");
    approach(t);t.mouthContact(Tank::gulpSeconds);t.advance(.25f,climate);
    assert(t.farewell.active() && live.pose(t)==t.farewell.pose() && farewellPosition(t)==10);
    assert(send("autoDance,1")=="ok" && t.farewell.active() && !live.gain(t));
    assert(send("autoDance,0")=="ok" && farewellPosition(t)==10 && live.gain(t)>0);
    assert(ui.volume==volume && ui.soundOn && t.lagoon.farewellMusic());
    assert(send("knock,95,82")=="ok" && t.tapped && t.startled>0);
    assert(send("sound,0")=="ok" && !live.gain(t) && !t.autoDanceEnabled());
    assert(send("autoDance,1")=="ok" && !ui.soundOn && t.autoDanceEnabled());
    std::puts("PASS external dance only, queued songs, farewell, knock and volume remain independent");
}
static void checkConcert() {
    Tank t;UI ui;NetworkView net;Climate climate;SoundLog log;
    Live live{ui,net,climate,log,0,-1,nullptr};
    auto send=[&](const char* cmd) {return std::string_view(play::dispatch(t,cmd,&live));};
    assert(send("farewell,2")=="invalid" && send("farewell,-1")=="invalid");
    assert(t.enqueue(0) && t.enqueue(1));
    approach(t);t.mouthContact(Tank::gulpSeconds);
    assert(live.pose(t)>=0 && t.enqueue(2));
    t.advance(.25f,climate);
    ui.soundOn=false;
    assert(live.gain(t)==0 && live.pose(t)>=0 && t.farewell.active());
    ui.soundOn=true;
    assert(live.gain(t)>0 && farewellPosition(t)==10);
    for(int i=0;i<4;i++) t.advance(.25f,climate);
    assert(farewellPosition(t)==1010);
    t.musicPaused=true;live.externalPose=70;
    for(int i=0;i<28;++i) {
        t.advance(.25f,climate);
        assert(live.gain(t)==0 && farewellPosition(t)<0);
        assert(t.showTicks==12 && t.queued==2 && t.waitingCount==1);
    }
    t.advance(.25f,climate);
    assert(!t.farewell.active() && live.pose(t)==70 && !t.eco.concerts);
    t.musicPaused=false;live.externalPose=-1;
    for(int i=0;i<36*4;++i)t.advance(.25f,climate);
    assert(!t.showTicks && !t.queued && t.eco.concerts==3 && live.pose(t)<0);
    std::puts("PASS mid-phrase mute, unmute, external music and ordered song resumption");
}
static void slowFrames() {
    for(int delay:{10,40,200,260,430,750}) {
        march::Player reference,delayed;
        for(int ms=0;ms<march::milliseconds+delay;ms+=10) {
            int16_t a[160]{},b[160]{};
            reference.mix(a,160,5,ms);
            delayed.mix(b,160,5,std::min(8190,ms-ms%delay));
            assert(std::equal(std::begin(a),std::end(a),b));
        }
        // A consecutive catch can wrap the clock without an idle sample.
        int16_t a[160]{},b[160]{};
        reference.mix(a,160,5,0);delayed.mix(b,160,5,0);
        assert(std::equal(std::begin(a),std::end(a),b));
    }
    std::puts("PASS six frame intervals, no repeated samples or silent gaps, next track restart");
}
static void audio(const char* file) {
    Tank t;approach(t);t.mouthContact(Tank::gulpSeconds);
    TankSpeaker speaker;Rhythm mic;
    int16_t samples[160]{};
    FILE* pcm=file?std::fopen(file,"wb"):nullptr;
    assert(!file || pcm);
    int peak=0,blocks=0;
    auto silent=[&](){return std::all_of(std::begin(samples),std::end(samples),[](auto n){return n==0;});};
    for(int i=0;i<860;++i) {
        const int ms=farewellPosition(t);
        assert(!mic.listen(samples,speaker.maskingEcho(samples)) && mic.pose()<0);
        speaker.render(samples,160,5,0,Sky::Unknown,Sound::Silent,false,0,ms);
        if(ms>=0) {
            assert(std::abs(ms-blocks*10)<=1);
            ++blocks;
            for(auto n:samples)peak=std::max(peak,std::abs(int(n)));
            if(pcm)std::fwrite(samples,sizeof(samples),1,pcm);
        } else assert(silent());
        t.advance(.01f,{});
    }
    if(pcm)std::fclose(pcm);
    assert(blocks==820 && peak>800 && peak<2100 && silent());
    for(bool mute:{false,true}) {
        speaker.render(samples,160,3,0,Sky::Clear,Sound::Silent,false,0,950);
        assert(!silent());
        speaker.render(samples,160,3,0,Sky::Clear,Sound::Silent,!mute,0,mute?-1:960);
        assert(silent());
        speaker.render(samples,160,3,0,Sky::Clear,Sound::Wiper,false,0,-1);
        assert(!silent());
        speaker.render(samples,160,0,0,Sky::Clear,Sound::Silent,false,0,980);
        assert(silent());
    }
    // A client joining mid-march must get the same samples as the ongoing player.
    march::Player track;
    for(int ms=0;ms<march::milliseconds;ms+=10) {
        int16_t a[160]{},b[160]{};
        track.mix(a,160,5,ms);
        if(ms%70==0 || ms==8190) {
            march::Player joining;
            joining.mix(b,160,5,ms);
            assert(std::equal(std::begin(a),std::end(a),b));
        }
    }
    std::puts("PASS 8200 ms recording, mid-track seek, echo suppression, mute and independent care sounds");
}
static void appetite() {
    Shoal school;school.mode=2;
    for(int fullness=0;fullness<=100;++fullness) {
        assert(Shoal::huntPerMillion(fullness)==36u*(100-fullness));
        if(fullness<100) assert(Shoal::huntPerMillion(fullness)>Shoal::huntPerMillion(fullness+1));
    }
    for(int fullness:{0,25,50,51,75,99,100}) {
        unsigned selected=0;
        for(int id=1;id<=8;++id) {
            for(school.clock=0;school.clock<1000000;++school.clock) {
                bool roll=school.seeksPrey(id,fullness);
                assert(roll==school.seeksPrey(id,fullness));
                selected+=roll;
            }
        }
        const int expected=8*Shoal::huntPerMillion(fullness);
        assert(expected?selected && std::abs(int(selected)-expected)<6*std::sqrt(expected):!selected);
    }
    for(int tier=0;tier<6;++tier) {
        Tank t;t.setAuto(false);t.fishGroup(3);
        char line[40];std::snprintf(line,sizeof(line),"draw,41,1010%02xf0c001",128+((3+tier)<<3));
        assert(play::apply(t,line)==std::string_view("ok"));
        const int i=play::occupied(t,0);
        assert(i>=0);t.care.fish[i].settling=0;
        auto& f=t.state.stock[i];f.growth=100;f.fullness=28;
        const auto id=t.eco.genes[i].id;
        auto& s=t.lagoon.shoal;
        for(int shape=0;shape<8;++shape) {
            t.eco.genes[i].shape=shape;
            assert(t.canHunt(i));
        }
        auto& m=t.motion[i];m={108,95,1};
        const auto lip=t.lipAt(i,m);
        t.school[1]={m.visualX()+lip.dx,m.visualY()+lip.dy,1};
        for(unsigned j=0;j<20000 && t.leadHunter()<0;++j) {s.clock=j;t.seekPrey();}
        assert(t.leadHunter()==i && t.hunts[i].prey==1);
        t.mouthContact(0);assert(t.hunts[i].intake);
        t.mouthContact(Tank::gulpSeconds);
        assert(s.caught==1 && t.diary(id).meals==1 && f.fullness==53 && t.farewell.active());
    }
    std::puts("PASS eight identities, continuous appetite and six custom predator sizes");
}
static void decade() {
    // Exercise changing audiovisual preferences with a controlled supply of adult prey.
    Tank t;
    t.fishGroup(3);
    for(unsigned i=0;i<7300;++i) {
        auto& s=t.lagoon.shoal;
        s.clock=i*43200;s.age[1]=Shoal::adult;s.legacyProtection=1;
        t.setFarewell(i%2==0);
        approach(t);t.mouthContact(Tank::gulpSeconds);
        assert(s.caught==i+1 && t.farewell.active()==(i%2==0) && s.fish()==7);
        assert(t.farewell.scattering() && !t.farewell.pending);
        int audible=0;
        for(int n=0;n<136;++n) {
            t.farewell.step(.0625f);
            audible+=farewellPosition(t)>=0;
        }
        assert(!t.farewell.active() && !t.farewell.scattering() && audible==(i%2?0:132));
        assert(s.lastCatch.hunter==t.eco.genes[0].id);
        t.nextCue();
    }
    std::puts("PASS ten-year catch schedule, 7300 captures with alternating performances and legacy status");
}
static void musicDuringMarch() {
    std::array<int16_t,122880> src;
    FILE* f=std::fopen("main/tide_song.pcm","rb");
    assert(f && std::fread(src.data(),sizeof(src),1,f)==1);
    std::fclose(f);
    int failure=0;
    for(int mix:{0,1,2,3}){
        int triggered=0,slowest=0,knocks=0;
        for(int lag:{0,117,167,318,753,875,1430,1783,2192,2911}){
            Rhythm mic;TankSpeaker speaker;
            std::array<int16_t,144000> played{};
            int16_t pcm[160]{};
            bool heard=false;
            for(int b=0;b<820;b++){
                for(int j=0;j<160;j++){
                    int i=b*160+j,idx=i-160-lag;
                    int v=idx>=0 && mix!=1?played[idx]/3:0;
                    if(mix>=2 && idx>320)v+=played[idx-313]/12;
                    if(mix && b>=80)v+=src[(i+lag*3)%src.size()]/(mix==3?8:4);
                    pcm[j]=v;
                }
                if(mic.listen(pcm,speaker.maskingEcho(pcm)))++knocks;
                bool on=mic.pose()>=0;
                if(on && !heard){triggered++;heard=true;slowest=std::max(slowest,(b-80)*10);}
                speaker.render(played.data()+160*b,160,3,0,Sky::Unknown,Sound::Silent,on,0,b*10);
            }
        }
        std::printf("mix %d entered %d, slowest %d ms, knocks %d\n",mix,triggered,slowest,knocks);
        if(triggered!=(mix?10:0)||knocks||slowest>5000)failure++;
    }
    assert(!failure);
    std::puts("PASS delayed march echoes and simultaneous external music");
}
int main(int argc,char** argv) {
    outcomes();switchDuringCatch();externalDanceOnly();slowFrames();appetite();checkConcert();musicDuringMarch();audio(argc>1?argv[1]:nullptr);decade();
}
