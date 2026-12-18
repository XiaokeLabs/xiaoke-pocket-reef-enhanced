// SPDX-License-Identifier: MIT
#include "play.hpp"
#include <cstdio>
#include <cassert>
using namespace band;
int main(){
 for(int scenario=0;scenario<4;scenario++) {
   int cases=0, early=0, remaining=0, noAir=0, latest=0, soonest=2000, weak=0;
   const char *commands[]={"sweep,12","sweep,9","sweep,14","feed,151"};
   for(int offset: {0,21,44,58}){
     for(int delay : {1,10,20,40,64,80,105,140}){
       Tank t;t.state.seconds=offset;t.patrol=230;
       if(scenario==0){
         for(int i=0;i<3;i++)t.care.bed[i].film=48;
         t.restorePositions();
       }
       if(scenario==1||scenario==2) for(int z=0;z<3;z++)for(int i=0;i<6;i++){
         if(scenario==1)t.addDirt(25+z*80+i*4,3);
         else t.deposits.shed(t.care,25+z*80+i*4);
       }
       if(scenario==3)t.state.stock[0].fullness=39;
       assert(t.care.automatic);
       assert(std::string_view(play::apply(t,commands[scenario]))=="ok");
       for(int n=0;n<delay;++n)t.advance(.1f,{});
       if(t.job.action==Action::Idle)continue;
       t.care.oxygen=12;
       int start=-1; ++cases;
       for(int n=1;n<=400;++n){
         t.advance(.1f,{});
         if(t.job.action==Action::Air&&start<0){
           start=n;
           if(t.care.cursor==0)early++;
         }
       }
       if(t.care.oxygen<60)weak++;
       if(t.remainingZones)remaining++;
       if(start<0)noAir++;
       else {latest=std::max(start,latest);soonest=std::min(start,soonest);}
     }
   }
   assert(!weak && !remaining && !noAir && latest<=11 && cases>0);
   printf("PASS %s n=%d air_before_first_log=%d first_air=%.1f..%.1fs never=%d oxygen_under_60_at_40s=%d pending_zones_at_40s=%d\n",commands[scenario],cases,early,soonest*.1,latest*.1,noAir,weak,remaining);
 }
}
