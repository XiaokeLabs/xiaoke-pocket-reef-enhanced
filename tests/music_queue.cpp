// SPDX-License-Identifier: MIT
#include "play.hpp"
#include "rhythm.hpp"
#include <cstdio>
#include <cassert>
#include <fstream>
using namespace band;
int main() {
 setbuf(stdout,nullptr);
 std::array<int16_t,122880> src;
 std::ifstream f("main/tide_song.pcm",std::ios::binary);f.read(reinterpret_cast<char*>(src.data()),sizeof(src));assert(f.good());
 for(int test=0;test<5;test++){
  Tank t;t.setAuto(false); UI ui;NetworkView net;Climate c;SoundLog log;Live live{ui,net,c,log,0,-1,nullptr};
  if(test==4) t.setAutoDance(false);
  Rhythm detector; TankSpeaker speaker;
  int64_t beatAt=0;int beat=0,first=-1,audible=0,masked=0;bool extAtEnqueue=false;
  for(int b=0;b<7000;b++){
   live.now=1000+10*b;
   const bool outside=(test==1||test==3)?b>=300:(test==0||test==4);
   int16_t pcm[160],out[160];
   for(int i=0;i<160;i++)pcm[i]=outside?src[(b*160+i)%src.size()]/5:0;
   detector.listen(pcm,speaker.maskingEcho(pcm));live.externalPose=detector.pose();
   if(live.externalPose>=0&&first<0)first=b;
   Sound cue=Sound::Silent;
   if(b==300 && test!=3) {
    extAtEnqueue=live.externalPose>=0;
    for(auto cmd:{"song,0","song,1","song,2","song,1","song,0"})
      assert(std::string_view(play::apply(t,cmd,&live))=="ok");
   }
   if(b%4==0){
    t.musicPaused=live.followingMusic(t);t.advance(.04f,c);
    if(!t.musicPaused&&t.showTicks&&int64_t(live.now)-beatAt>=480){
     constexpr int notes[][8]={{0,1,2,1,0,2,1,0},{2,2,1,0,1,1,0,2},{0,0,1,2,2,1,0,1}};
     beatAt=live.now;cue=Sound(int(Sound::Note)+notes[t.song][beat++%8]);
    }
   }
   speaker.render(out,160,2,0,Sky::Clear,cue,live.followingMusic(t),0);
   if(speaker.maskingEcho())masked++;
   if(std::any_of(out,out+160,[](int16_t x){return x!=0;}))++audible;
  }
  if(test!=2) assert(first>=0 && first<(test==0||test==4?200:500));
  if(test==0 || test==1) assert(!t.eco.concerts && t.waitingCount+int(t.queued>0)+int(t.showTicks>0)==5);
  if(test==2) assert(first<0 && t.eco.concerts==5 && audible>0);
  if(test==3) assert(!audible);
  if(test==4) assert(extAtEnqueue && !t.musicPaused && t.eco.concerts==5 && audible>0 && live.pose(t)<0);
  printf("PASS case=%d external-at-enqueue=%d first-detected-from-start-ms=%d completed=%u pending=%d audible-speaker-blocks=%d masked=%d\n",test,extAtEnqueue,first<0?-1:(first-(test==0||test==4?0:300))*10,t.eco.concerts,t.waitingCount+int(t.queued>0)+int(t.showTicks>0),audible,masked);
  if(test<2) {
   t.musicPaused=false;
   for(int i=0;i<61;i++) t.advance(1.f,c);
   assert(t.eco.concerts==5 && !t.waitingCount && !t.queued && !t.showTicks);
  }
 }
}
