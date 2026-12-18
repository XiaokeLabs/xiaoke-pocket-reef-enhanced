// SPDX-License-Identifier: MIT
// Compare the exercised verbs with those compiled in main/play.hpp.
// Each test runs with a new in-memory tank.
#include "play.hpp"
#include <cstdio>
#include <set>
#include <string>
#include <cassert>
using namespace band;

int main(){
    std::set<std::string> passed;
    setbuf(stdout,nullptr);
    auto accept=[&](Tank& t,std::string line){
        UI u;NetworkView n;Climate c;SoundLog l;
        Live v{u,n,c,l,0,-1,[](int){return true;}};
        auto label=line.substr(0,line.find(','));
        const auto result=std::string_view(play::apply(t,line,&v));
        if(result!="ok"){
            printf("FAIL %s %.*s\n",line.c_str(),int(result.size()),result.data());
            std::abort();
        }
        char before[play::replyLimit],after[play::replyLimit];
        assert(play::describe(t,before,sizeof(before),&v));
        assert(std::string_view(play::apply(t,label+",",&v))=="invalid");
        assert(play::describe(t,after,sizeof(after),&v));
        assert(std::string_view(before)==std::string_view(after));
        passed.insert(label);
    };
    for(auto line:{"skin,1","admit,8","auto,0","autoDance,0","city,2","decor,1","draw,41,80808001ff01","feed,96",
                   "garden,112","handword,53c,000080ffff02","knock,120","lamp,1",
                   "move,3120199","prism,01220201122218","refuge,0","reset,0",
                   "song,2","farewell,0","sound,0","theme,0","toy,2","toys,0","volume,4","word,012000101,42,c0"}){
        Tank t;accept(t,line);
    }
    { Tank t;assert(t.admit(8) && t.admit(9));accept(t,"welcome,80"); }
    { Tank t;accept(t,"shell,"+std::to_string(t.care.shell)); }
    { Tank t;accept(t,"draw,41,80808001ff01");accept(t,"visit,0");accept(t,"erase,0"); }
    { Tank t;accept(t,"refuge,0");accept(t,"return,0"); }
    { Tank t;accept(t,"word,012000101,42,c0");accept(t,"unword,00000001"); }
    { Tank t;t.care.oxygen=30;accept(t,"service,6"); }
    { Tank t;t.growth(0)=84;accept(t,"trim,0"); }
    { Tank t;t.deposits.shed(t.care,40);accept(t,"leaves,0"); }
    for(auto line:{"sweep,9","vacuum,0"}){Tank t;t.addDirt(24,6);accept(t,line);}
    for(bool spot:{true,false}){
        Tank t;t.care.bed[0].film=58;t.restorePositions();
        int cell=0;while(cell<12&&!t.deposits.glass[cell])cell++;
        assert(cell<12);accept(t,spot?"spot,"+std::to_string(cell):"wipe,0");
    }
    for(int op=0;op<=12;op++) {
        Tank t;t.care.found=3;
        int id=0,x=120;
        if(op==0) {id=3;x=148;}
        if(op==1)x=181;
        if(op==3)t.growth(0)=90;
        if(op==4){t.growth(0)=90;x=180;}
        if(op==5||op==11)id=1;
        if(op==6){assert(t.fishGroup(1));t.lagoon.shoal.energy=35;}
        if(op==7){assert(t.fishGroup(1));t.lagoon.shoal.age={};}
        if(op==8||op==10)id=2;
        if(op==9){id=3;x=163;}
        if(op==12)assert(t.fishGroup(1));
        auto line="eco,"+std::to_string(t.lagoon.garden.revision)+","+std::to_string(op)+","+
                  std::to_string(id)+","+std::to_string(x)+",199";
        accept(t,line);printf("PASS eco-op %d\n",op);
    }
    for(const auto& name:passed)printf("PASS verb %s\n",name.c_str());
    printf("PASS direct commands=%zu empty-payload-rejections=%zu eco-ops=13\n",passed.size(),passed.size());
}
