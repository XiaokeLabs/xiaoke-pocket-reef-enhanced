// SPDX-License-Identifier: MIT
#include "rhythm.hpp"
#include "soundscape.hpp"
#include <cstdio>
#include <fstream>
#include <cassert>
using namespace band;
int main() {
 std::array<int16_t,122880> src;
 std::ifstream f("main/tide_song.pcm",std::ios::binary);f.read(reinterpret_cast<char*>(src.data()),sizeof(src));assert(f.good());
 for(int delay: {-300,-100,-25,0,25,50,100,125,150,200,300}) { int s=2;
  int count=0,slow=0,missed=0,entered=0,retained=0,restart=0,active=0;
  for(int i=0;i<24;i++){
   uint32_t rng=1723+i;
   Rhythm rhythm; TankSpeaker speaker;
   int first=-1, exit=-1,second=-1,noiseActive=0;
   for(int b=-300;b<2400;b++){
    int16_t pcm[160],out[160];
    for(int n=0;n<160;n++){
     int v=((b>=0&&b<600)||(b>=1800))?src[(b*160+n+3811*i)%src.size()]/5:0;
     rng=rng*1664525u+1013904223u;
     const double hiss=(int(rng>>16)-32768)/32768.;
     const double t=b*.01+n/16000.;
     const int freq=s==3?250:s==4?150:125;
     if(s==1||s==2||s==3||s==4) {
       if(b>=600+delay || s==1) v+=int(460*std::sin(6.283185307*freq*t)+75*hiss);
     }
     if(s==5) v+=int(75*hiss);
     pcm[n]=v;
    }
    rhythm.listen(pcm,speaker.maskingEcho(pcm));
    bool playing=rhythm.pose()>=0;
    speaker.render(out,160,s==6?2:0,.6f,Sky::Rain,(s==6&&b%200==0)?Sound::Feed:Sound::Silent,playing,30);
    if(b<0)noiseActive+=playing;
    if(b>=0&&b<600&&playing&&first<0)first=b;
    if(b>=600&&b<1800&&!playing&&exit<0)exit=b-600;
    if(b>=1100&&b<1800&&playing)active++;
    if(b>=1800&&playing&&second<0)second=b-1800;
   }
   ++count;
   if(first<0)++missed;
   slow=std::max(slow,first);if(noiseActive)++entered;
   if(exit<0)++retained;
   if(exit>=0&&second>=0)++restart;
  }
  char labels[3][30]{};snprintf(labels[s],30,"fan-delay=%dms",delay*10);
  assert(!entered && !missed && !retained && restart==count);
  printf("PASS %-22s n=%d early=%d missed=%d slowest=%dms still_on_12s=%d on_5_to_12s=%d/%d reentry=%d\n",labels[s],count,entered,missed,slow*10,retained,active,count*700,restart);
 }
}
