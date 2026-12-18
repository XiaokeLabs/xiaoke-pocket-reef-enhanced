// SPDX-License-Identifier: MIT
// Feed the real 16 kHz listener. No wall clock, speaker or external samples required.
#include "rhythm.hpp"
#include <cassert>
#include <cstdio>
#include <fstream>

using namespace band;

struct Replay {
    Rhythm rhythm;
    std::array<int16_t,Rhythm::blockSize> pcm{};
    int first=-1,active=0,loss=0,step=0,previous=-1;
    void block(int b,bool echo=false) {
        rhythm.listen(pcm.data(),echo);
        const int pose=rhythm.pose();
        if(pose>=0) {
            if(first<0) first=b;
            if(previous>=0) step=std::max(step,(pose+512-previous)%512);
            ++active;
        } else if(first>=0) ++loss;
        previous=pose;
    }
    void result(const char *name) {
        std::printf("%-20s first=%5d ms active=%4d lost=%4d max-step=%d\n",name,first<0?-1:first*10,active,loss,step);
        std::fflush(stdout);
    }
    void stop() {
        pcm.fill(0);
        for(int i=0;i<190;++i)rhythm.listen(pcm.data());
        assert(rhythm.pose()<0);
    }
};

// Keep start latency and phase continuity under test across different
// excerpts of the included song. The quiet lead-in and tail include DC
// and the same low-level noise as the music.
static void playbackSweep(){
    std::array<int16_t,122880> track{};
    std::ifstream source("main/tide_song.pcm",std::ios::binary);
    source.read(reinterpret_cast<char*>(track.data()),sizeof(track));assert(source.good());
    constexpr int divisor[]={3,8,16,32};
    constexpr double speed[]={.78,.9,1,1.1,1.24,1.35};
    std::array<int,96> times{};
    for(int test=0;test<96;++test) {
        Replay s;
        uint32_t rng=1723+test;
        const size_t start=test*3811%track.size();
        for(int b=-150;b<1230;++b) {
            const bool playing=b>=0 && b<1000;
            for(int i=0;i<Rhythm::blockSize;++i) {
                rng=1664525u*rng+1013904223u;
                const int hiss=(int(rng>>16)-32768)*(test/24*4)/32768;
                const int offset=int((b*Rhythm::blockSize+i)*speed[test%6]);
                const int music=playing?track[(start+offset)%track.size()]/divisor[test/6%4]:0;
                s.pcm[i]=int16_t(120+hiss+music);
            }
            if(playing)s.block(b);
            else {
                s.rhythm.listen(s.pcm.data());
                if(b<0)assert(s.rhythm.pose()<0);
            }
        }
        assert(s.first>=0 && s.first<=240 && !s.loss && s.step<15 && s.rhythm.pose()<0);
        times[test]=s.first*10;
    }
    std::sort(times.begin(),times.end());
    std::printf("PASS music 96 excerpts, median=%d ms slowest=%d ms\n",(times[47]+times[48])/2,times.back());
}

int main(int argc,char**argv) {
    playbackSweep();
    const auto wave=[](double hz,double t){return std::sin(6.283185307*hz*t);};
    uint32_t rnd=1001;
    const auto noise=[&](){rnd=rnd*1664525u+1013904223u;return int(rnd>>16)/32768.-1;};
    for(int test=0;test<7;++test) {
        Replay s;
        for(int b=0;b<1800;++b){
            for(int i=0;i<160;++i) {
                const double t=b*.01+i/16000.;
                double v=0;
                switch(test){
                    case 0:v=b%50<2?4700*noise():0;break;
                    case 1:v=b%37<3?4400*wave(660,t)*std::exp(-55*std::fmod(t,.37)):0;break;
                    case 2:v=(b%60<12?700:45)*noise();break;
                    case 3:v=460*wave(125,t)+75*noise();break;
                    case 4:v=b%30==0?4400*noise():100*noise();break;
                    case 5:v=(b%53<5 || b%41==0 || b%72==0)?2100*noise():25*noise();break;
                    case 6:v=850*wave(261+(b/25%4)*47,t);break;
                }
                s.pcm[i]=int16_t(v);
            }
            s.block(b,test==6);
        }
        const char* labels[]={"claps","key clicks","pulsed noise","fan","typing","random impacts","speaker echo"};
        s.result(labels[test]);
        assert(s.first<0);
    }
    for(int test=0;test<5;++test){
        Replay s;
        std::ifstream song("main/tide_song.pcm",std::ios::binary);
        const int notes[]={261,330,392,294,349,440};
        for(int b=0;b<1600;b++){
            if(b%768==0)song.seekg(0);
            song.read(reinterpret_cast<char*>(s.pcm.data()),320);
            assert(song.good());
            for(int i=0;i<160;i++){
                const double t=b*.01+i/16000.;
                if(test==0)s.pcm[i]/=5;
                if(test==1)s.pcm[i]=int16_t(s.pcm[i]/36.+noise()*5);
                if(test==2)s.pcm[i]=int16_t(s.pcm[i]/(b>390 && b<760?105.:5.)+noise()*3);
                if(test==4 && b>360 && b<720){
                    const double f=notes[(b/38)%6];
                    s.pcm[i]=int16_t(9*wave(f,t)+10*wave(f*1.25,t)+11*wave(f*1.5,t));
                }
                if(test==3){
                    const int f=notes[(b/42)%6];
                    s.pcm[i]=int16_t(620*wave(f,t)+114*wave(2*f,t)+50*noise());
                }
            }
            s.block(b);
        }
        const char* labels[]={"tide duet","soft playback","quiet 3.7s passage","unmetered notes","quiet 3.6s chords"};
        s.result(labels[test]);
        assert(s.first>=0 && s.first<220 && !s.loss && s.step<15);
        s.stop();
    }
    // Optional negative fixtures are 16 kHz, signed 16-bit mono speech.
    for(int a=1;a<argc;a++){
        std::ifstream input(argv[a],std::ios::binary);assert(input.good());
        Replay s;int b=0;
        while(input.read(reinterpret_cast<char*>(s.pcm.data()),320))s.block(b++);
        s.result(argv[a]);
        assert(b>0 && s.first<0);
    }
}
