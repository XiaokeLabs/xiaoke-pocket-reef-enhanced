// SPDX-License-Identifier: MIT
#pragma once
#include "drawing.hpp"
#include "tank.hpp"

namespace band {
inline constexpr Color drawingInks[]={rgb(255,125,80),rgb(255,203,62),rgb(80,225,183),rgb(84,184,255),
                                     rgb(187,147,255),rgb(255,131,181),rgb(255,255,255),rgb(19,47,75)};
inline void drawingFish(Art& a,Swimmer pos,const Sketch& fish,int growth) {
    const auto fit=fish.fit(growth);
    // Project each stroke once. Subdivide long lines so even a two-point
    // drawing bends, without cross-fading two mirrored copies of the ink.
    float half=1;
    for(unsigned i=0;i<fish.size;++i)
        half=std::max(half,std::abs(fish.path[i].x-fit.x)*fit.scale);
    const float flex=pos.curl();
    float u=0,v=0;
    for(unsigned i=0;i<fish.size;++i) {
        const auto p=fish.path[i];
        const bool start=!i || (p.ink&128);
        const auto prev=start?p:fish.path[i-1];
        const int pieces=1+int(std::abs(p.x-prev.x)*fit.scale*flex/7);
        for(int j=1;j<=pieces;++j) {
            const float f=float(j)/pieces;
            const float dx=(prev.x+(p.x-prev.x)*f-fit.x)*fit.scale;
            const float dy=(prev.y+(p.y-prev.y)*f-fit.y)*fit.scale*.66f;
            const auto pt=pos.inkPoint(dx,dy,half);
            const float x=pos.x+pt.dx*a.animalScale(),y=pos.y+pt.dy*a.animalScale();
            if(start) {u=x;v=y;}
            const auto ink=reef::mix(drawingInks[p.ink&7],rgb(6,38,59),unsigned(pos.z*(a.neon?34:80)));
            if(a.neon) {
                a.pen.glowLine(u,v,x,y,ink,1.15f*pos.projection());
            } else a.pen.drawLine(u,v,x,y,ink,2.15f*pos.projection());
            u=x;v=y;
        }
    }
}
inline void floatingWords(Art& art,const Tank& tank,int margin,int lift) {
    constexpr Color colors[]={rgb(255,255,255),rgb(70,231,226),rgb(255,123,185),
        rgb(255,218,97),rgb(181,155,255),rgb(90,175,255)};
    for(size_t slot=0;slot<tank.floatingText.items.size();++slot) {
        const auto& word=tank.floatingText.items[slot];
        if(!word.id) continue;
        const auto center=tank.wordPose(slot,margin,lift);
        const float phase=tank.elapsed*2.4f+word.id%17;
        if(center.y+word.height*.5f+5<art.pen.top() || center.y-word.height*.5f-5>=art.pen.bottom()) continue;
        if(word.handwritten()) {
            float u=0,v=0;
            for(unsigned i=0;i<word.pointCount();++i) {
                const auto p=word.point(i);
                const float x=center.x+(p.x/255.f-.5f)*(word.width-2);
                const float y=center.y+(p.y/255.f-.5f)*(word.height-2)+1.5f*std::sin(phase-p.x*.018f);
                const auto color=drawingInks[p.ink&7];
                if(p.ink&128) art.line(x,y,x,y,color,1.8f);
                else art.line(u,v,x,y,color,1.8f);
                u=x;v=y;
            }
            continue;
        }
        const int left=int(center.x)-word.width/2, top=int(center.y)-word.height/2;
        const Color ink=colors[word.color];
        for(int x=-2;x<word.width+2;++x) {
            int wave=int(std::round(1.25f*std::sin(phase-4.59f*x/word.width)));
            for(int y=std::max(-2,art.pen.top()-top-wave);y<std::min(int(word.height)+2,art.pen.bottom()-top-wave);++y) {
                const int px=left+x,py=top+y+wave;
                const unsigned at=word.coverage(x,y);
                if((word.style || art.neon) && !at) {
                    const unsigned near=std::max({word.coverage(x-1,y),word.coverage(x+1,y),
                        word.coverage(x,y-1),word.coverage(x,y+1)});
                    if(near) art.pen.drawPixel(px,py,ink,near*(word.style==1?23:47));
                    else if(word.style==3 && (word.coverage(x-2,y) || word.coverage(x+2,y) ||
                                               word.coverage(x,y-2) || word.coverage(x,y+2)))
                        art.pen.drawPixel(px,py,ink,25);
                }
                if(at) {
                    Color fill=ink;
                    if(word.style==1) fill=reef::mix(ink,prism::white,std::max(0,150-9*y));
                    if(word.style>=2) fill=reef::mix(ink,prism::white,word.style==2?143:80);
                    art.pen.drawPixel(px,py,fill,85*at);
                }
            }
        }
    }
}
template<class Painter>
inline void careTools(Painter& a,const Tank& tank,int margin,int lift,bool round=false) {
    auto& h=tank.care;auto job=tank.job;auto act=job.action;
    int left=margin+14,right=226-margin,bed=197-lift;
    float t=tank.elapsed;
    const float age=tank.jobAge();
    const float stage=std::clamp(std::min(age,7.7f-age)/.9f,0.f,1.f);
    const float reach=stage*stage*(3-2*stage);
    const auto mint=prism::mint,ice=prism::ice,blue=rgb(74,197,255),warm=rgb(255,171,65);
    const auto floorX=[&](float x){return margin?120+(x-120)*(92-margin)/96.f:x;};
    const auto glassY=[&](float y){return 56+margin+(y-68)*(bed-56-margin)/129.f;};
    const float waterY=margin+tank.water.surface(132);
    int z=job.zone;
    auto tool=a.translated(0,-int((1-reach)*206));
    switch(act) {
    case Action::Heat:
        tool.rect(right-4,81,9,69,ice);tool.rect(right-3,83,7,65,rgb(123,49,37));
        for(int j=0;j<6;++j) tool.line(right-3,91+j*9,right+3,87+j*9,warm,3);
        for(int j=0;j<8;++j) {
            const float x=right-9-3*std::sin(t+j),y=145-std::fmod(t*19+j*9,74.f);
            tool.line(x,y-1,x,y+1,warm,1.8f);
        }
        break;
    case Action::Cool:
        for(int j=0;j<4;++j) {
            float angle=t*8+j*1.5708f;
            tool.line(right-8,74,right-8+12*std::cos(angle),74+12*std::sin(angle),blue,5);
        }
        tool.oval(right-8,74,3,3,ice);tool.pen.drawCircle(right-8,74,15,ice);break;
    case Action::Air:case Action::Filter:case Action::Rinse:
        tool.rect(left-5,bed-19,12,17,blue);tool.rect(left-3,bed-17,8,12,prism::panel);
        for(int i=0;i<21;++i) {
            const float y=bed-20-std::fmod(i*43+t*(act==Action::Rinse?53:32),108.f);
            const float dx=act==Action::Air?0:(bed-y)*(100-h.clog)/190;
            tool.pen.drawCircle(left+dx+6*std::sin(i+t*3),y,1+i%3,ice);
        }
        break;
    case Action::Vacuum:case Action::Wipe:case Action::Leaves: {
        const auto& pass=tank.pass;
        if(!pass.length || age<=0 || age>=pass.duration()-.1f) break;
        const auto tip=pass.position(age);
        const float px=floorX(tip.x),since=age-pass.lastPickup/float(CleaningPass::rate);
        if(act==Action::Wipe) {
            const float y=glassY(tip.y);
            const int span=int(std::max(8.f,floorX(tip.x+11)-px));
            const float sway=tip.contact?1.3f*std::sin(age*15):0;
            a.line(px+sway,y-4,px+sway+3,y-13,mint,3);
            a.line(px-span+1+sway,y-4,px+span-1+sway,y-4,blue,5);
            a.line(px-span+1,y,px+span-1,y,ice,4);
            for(int j=-span;j<=span;j+=3) a.line(px+j,y-1,px+j+sway,y+2,blue);
            if(since<.19f) a.line(px-4,y+3,px+5,y+3,mint,1);
        } else {
            const float y=tip.y-lift;
            if(act==Action::Leaves) {
                a.line(px-16,y-47,px,y-14,mint,2);
                for(int j=-5;j<=5;j+=5) a.line(px+j,y-6,px,y+3,rgb(68,133,165));
                a.pen.drawCircle(px,y-6,8,ice);
                if(pass.removed) a.line(px-4,y-4,px+4,y-7,warm,3);
            } else {
                const int outlet=margin+12;
                a.line(right,outlet,px,y-5,blue,6);
                a.line(right,outlet,px,y-5,rgb(16,74,114),3);
                a.tri(px,y-9,px-5,y-1,px+5,y-1,blue);
                a.line(px-5,y-1,px+5,y-1,ice,2);
                // Only material actually lifted by this nozzle enters the hose.
                for(int k=0;k<3 && pass.removed;++k) {
                    float f=(since-.045f*k)/.55f;
                    if(f<0 || f>1) continue;
                    const float u=std::min(1.f,8*f);
                    const float fromX=floorX(pass.pickupX),fromY=pass.pickupY-lift;
                    const float x=fromX+(px-fromX)*u+(right-px)*f;
                    const float y0=fromY+(y-5-fromY)*u+(outlet-y+5)*f;
                    a.line(x,y0,x,y0,warm,2);
                }
            }
        }
        break;
    }
    case Action::Exchange:case Action::Refill: {
        const bool fill=act==Action::Refill || job.age>=4;
        const float exchange=act==Action::Refill?1.f:std::clamp((age-3.65f)/.7f,0.f,1.f);
        const float depth=116+(waterY+3-116)*exchange*exchange*(3-2*exchange);
        const float tip=margin+10+(depth-margin-10)*reach;
        const float tubeX=right-11*reach;
        a.line(right,margin+10,tubeX,tip,blue,5);
        a.line(tubeX-4,tip,tubeX+4,tip,ice,2);
        for(int j=0;j<8;++j) {
            float f=std::fmod(t*.52f+j/8.f,1.f);if(!fill) f=1-f;
            const float x=right+(tubeX-right)*f,y=margin+10+(tip-margin-10)*f;
            a.line(x,y-1,x,y+1,fill?ice:warm,1.8f);
        }
        break;
    }
    case Action::Trim: {
        const auto pos=tank.location(z);
        const int px=placeX(pos,margin,round);
        const bool surface=Garden::floating(tank.species(z));
        const int y=surface?margin+tank.water.surface(px)+6:pos.y-lift-tank.trimHeight(z)-(Garden::attached(tank.species(z))?7:0);
        if(surface) {
            tool.line(px-16,y-32,px,y,warm,2);
            tool.pen.drawCircle(px,y,8,ice);tool.line(px-7,y,px+7,y,ice);
            break;
        }
        for(int d:{-1,1}) {
            const float w=std::min(std::abs(age-5)*9,6.f);
            tool.line(px-9,y-d*w,px+10,y+d*w,ice,2);tool.pen.drawCircle(px-10,y-d*w,3,warm);
        }
        if(job.age>=5 && job.age<7) for(int k:{-1,1}) {
            if(k>0 && tank.transplant>=0) {
                const float u=std::clamp((age-5)*.5f,0.f,1.f);
                const float v=u*u*(3-2*u);
                const float x=px+(placeX(tank.destination,margin,round)-px)*v;
                const float h=y+(tank.destination.y-lift-y)*v-14*std::sin(u*3.14159f);
                a.line(x,h,x+2,h-8,rgb(126,213,106),2);
                a.line(x+1,h-4,x-3,h-7,rgb(169,234,148),2);
                continue;
            }
            const float f=std::clamp((age-5)*.5f,0.f,1.f);
            const float fy=y+f*(bed+2-y),fx=px+k*(4+3*std::sin(f*3.14159f));
            a.line(fx-2,fy+1,fx+2,fy-1,rgb(137,211,94),2);
        }
        break;
    }
    case Action::Feed:case Action::Nursery:
        for(auto& p:tank.food) if(p.active) {
            a.oval(std::clamp(int(p.x),left,right),waterY-4,5,3,warm);break;
        }
        break;
    case Action::Settle:case Action::Rescue:
        for(int j=0;j<3;++j) a.pen.drawCircle(120,151,8+(j*7+int(t*8))%22,mint);
        break;
    default:break;
    }
}
inline void careScene(Art& a,const Tank& tank,int margin,int lift,bool round=false) {
    auto& h=tank.care;
    int bed=197-lift;
    float t=tank.elapsed;
    const auto zoneX=[&](int z){return 120+(z-1)*(76-margin/2);};
    const auto mint=prism::mint,warm=rgb(255,171,65);
    const auto floorX=[&](float x){return int(std::round(margin?120+(x-120)*(92-margin)/96.f:x));};
    const auto glassY=[&](float y){return int(std::round(56+margin+(y-68)*(bed-56-margin)/129.f));};
    const auto& map=tank.deposits;
    for(int tile=0;tile<36;++tile) {
        auto bits=map.glass[tile];
        const int z=tile/12,cell=tile%12;
        for(int k=0;bits && k<12;++k) if(bits&(1<<k)) {
            const int x=floorX(Deposits::speckX(z,cell,k)),y=glassY(Deposits::speckY(cell,k));
            for(int dx=-2;dx<=2;++dx) for(int dy=-2;dy<=2;++dy)
                a.pen.drawPixel(x+dx,y+dy,rgb(107,173,74),std::max(0,165-24*(dx*dx+dy*dy)));
        }
    }
    for(int i=0;i<240;++i) if(map.bottom[i]) {
        const int x=floorX(i),y=Deposits::floorY(i)-lift;
        a.oval(x,y,2,1,rgb(130,73,41));
        a.oval(x-1,y-1,1,1,rgb(248,184,104));
        if(map.bottom[i]>3) a.oval(x+1,y-2,1,1,rgb(210,121,66));
    }
    for(int i=0;i<48;++i) if(map.leaves[i]) {
        int x=floorX(Deposits::leafX(i));
        a.line(x-3,bed+4,x+3,bed+1,rgb(205,164,66),3);
        if(map.leaves[i]>1) a.line(x-3,bed,x+3,bed+2,rgb(172,139,58),2);
    }
    auto snail=tank.eco.cleaners[0],shrimp=tank.eco.cleaners[1];
    int x=zoneX(snail.zone)+int(18*std::sin(t*.13f));
    int sx=zoneX(shrimp.zone)+int(20*std::cos(t*.39f));
    int sy=bed-9-(shrimp.rest?0:int(3+3*std::sin(t*1.9f)));
    if(a.neon) {
        const auto pink=rgb(255,127,205),blue=rgb(65,213,255);
        a.line(sx-6,sy,sx,sy-3,pink);a.line(sx,sy-3,sx+6,sy-1,pink);
        a.line(sx+6,sy-1,sx,sy+2,pink);a.line(sx,sy+2,sx-6,sy,pink);
        for(int d:{-1,1}) {
            a.line(sx-6,sy,sx-10,sy+3*d,pink);a.line(sx+5,sy-1,sx+10,sy-5+d*2,blue);
        }
        for(int k=-1;k<=1;++k) a.line(sx+k*2,sy+1,sx+k*2-1,sy+4,pink);
        a.pen.drawPixel(sx+3,sy-1,prism::white);
        if(snail.rest) x=zoneX(snail.zone);
        a.line(x-7,bed,x+6,bed,mint);a.line(x+5,bed,x+8,bed-5,blue);
        a.pen.drawCircle(x-1,bed-4,4,blue);a.pen.drawCircle(x-1,bed-4,2,mint);
        a.line(x-1,bed-5,x-2,bed-3,mint);a.pen.drawPixel(x+8,bed-5,prism::white);
    } else {
    a.oval(sx,sy,5,2,rgb(255,124,85));a.tri(sx-4,sy,sx-9,sy-3,sx-9,sy+2,warm);
    a.pen.drawPixel(sx+3,sy-1,prism::white);
    a.line(sx+4,sy-1,sx+9,sy-5,prism::peach);
    for(int leg=-1;leg<=1;++leg) a.line(sx+leg*2,sy+1,sx+leg*2-1,sy+4,prism::peach);
    if(snail.rest) x=zoneX(snail.zone);
    a.oval(x,bed,6,2,rgb(245,177,130));a.oval(x-1,bed-3,4,4,rgb(209,114,77));
    a.pen.drawCircle(x-1,bed-3,2,prism::peach);a.line(x+4,bed,x+7,bed-4,mint);
    }
    int shellX=zoneX(h.shell);
    for(int k=-2;k<=2;++k) a.line(shellX,bed+2,shellX+3*k,bed-4+std::abs(k),k%2?prism::rose:warm,2);
    if(tank.lamp) {
        int lampY=margin+28;
        a.rect(124,lampY-4,16,3,rgb(86,133,133));a.rect(121,lampY,22,3,warm);
        a.rect(124,lampY+3,16,2,prism::lemon);
        for(int y=std::max(lampY+5,a.pen.top());y<std::min(lampY+97,a.pen.bottom());++y) {
            int d=y-lampY,span=8+d/3;
            for(int dx=-span;dx<=span;++dx)
                a.pen.drawPixel(132+dx,y,prism::lemon,(100-d)*(span-std::abs(dx))/span);
        }
    }
    careTools(a,tank,margin,lift,round);
}
}
