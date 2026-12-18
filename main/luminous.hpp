// SPDX-License-Identifier: MIT
#pragma once
#include "drawing.hpp"
#include "luminous_paths.hpp"
#include "tank.hpp"

namespace band::luminous {
constexpr Color cyan=rgb(67,225,255),violet=rgb(183,142,255),mint=rgb(80,255,191);
constexpr Color gold=rgb(255,216,109),pink=rgb(255,131,209),blue=rgb(83,146,246);
constexpr Color ice=rgb(197,252,255),ink=rgb(1,4,14);
struct Point {float x,y;};
// Render filaments in physical pixels. Local coordinates follow the
// projected body, while the small halo remains readable at fry size.
struct Pen {
    Art& a;
    float x,y,q,turn,tilt;
    bool neon;
    Point at(float u,float v) const {
        return {x+q*u,y+q*(v+u*tilt)};
    }
    void stroke(Point p,Point b,Color c,float width=1.f) const {
        if(std::max(p.y,b.y)+3<a.pen.top() || std::min(p.y,b.y)-3>=a.pen.bottom()) return;
        if(neon) a.pen.glowLine(p.x,p.y,b.x,b.y,c,width);
        else a.line(p.x,p.y,b.x,b.y,c,width);
    }
    void spot(float u,float v,Color c) const {
        auto p=at(u,v);a.pen.drawSubpixel(p.x,p.y,c);
    }
    void fill(Point p,Point b,Point d,Color c) const {
        if(std::max({p.y,b.y,d.y})+2<a.pen.top() || std::min({p.y,b.y,d.y})-2>=a.pen.bottom()) return;
        a.tri(p.x,p.y,b.x,b.y,d.x,d.y,c);
    }
};
// Lines are generated from the same paths as the LAN canvas. Project once
// per vertex, without raster scaling or temporary frame allocations.
template<size_t N,class Project>
inline void trace(const Pen& pen,const int8_t (&data)[N],const Color (&inks)[4],Project project) {
    size_t n=0;
    while(n<N) {
        const int inkId=data[n++],count=data[n++];
        Point prev=project(data[n],data[n+1]);n+=2;
        for(int j=1;j<count;++j,n+=2) {
            auto next=project(data[n],data[n+1]);
            pen.stroke(prev,next,inks[inkId],inkId==0?1.12f:inkId==1?1.f:.81f);
            prev=next;
        }
    }
}
// The contour and phase samples are shared with the LAN canvas.
// Keep the mouth at the feeding contact while both wings bank edge-on.
struct MantaPose {
    const Pen& p;
    float phase,heading,fold,bank,t,h,weight;
    int index;
    static constexpr int count=std::size(contours::mantaStroke);
    MantaPose(const Pen& pen,float angle,float dir):p(pen),phase(angle),heading(dir) {
        fold=1-p.turn*p.turn;bank=dir*fold;
        const float s=angle*(count/6.283185307f);
        const int step=int(std::floor(s));
        index=(step%count+count)%count;
        t=s-step;h=t*(1-t)*.5f;weight=t*t*(3-2*t);
    }
    float sample(int j) const {
        const auto& rows=contours::mantaStroke;
        const float a=rows[(index+count-1)%count][j],b=rows[index][j];
        const float c=rows[(index+1)%count][j],d=rows[(index+2)%count][j];
        return b+weight*(c-b)+h*((1-t)*(c-a)+t*(b-d));
    }
    Point point(float u,float v) const {
        return p.at(u*p.turn+bank*(.57f*v+.011f*v*v),v);
    }
    Point tail(float f) const {
        const float v=f*((3.6f-1.3f*f)*std::sin(phase-3.8f*f+1.35f)+fold*(1+p.turn*heading)*5*f);
        return p.at(-(5+22*f)*p.turn+bank*5*f*(1-f),v);
    }
    float span(int side,int j) const {
        constexpr float spread[]={3,12,22,18,14,9};
        const int k=(side<0?0:12)+2*j;
        const float v=sample(k+1);
        return v+fold*(spread[j]-v)*.86f;
    }
    Point edge(int side,int j) const {
        return point(sample((side<0?0:12)+2*j),side*span(side,j));
    }
};
inline void ray(const Pen& p,float phase,Color rim,Color light,float heading) {
    const MantaPose pose(p,phase,heading);
    const Color tones[]={rim,light,ice,p.neon?rgb(67,153,255):reef::mix(blue,ink,70)};
    const auto root=pose.point(-5,0),nose=pose.point(18,0);
    auto last=root;
    for(int j=1;j<=8;++j) {
        const auto next=pose.tail(j*.125f);
        p.stroke(last,next,rim);last=next;
    }
    for(int side:{-1,1}) {
        Point edge[12]={root};
        for(int j=0;j<6;++j) edge[j+1]=pose.edge(side,j);
        edge[7]=pose.point(20,side*5);edge[8]=pose.point(23,side*4);
        edge[9]=pose.point(25,side*2);edge[10]=pose.point(21,side*2);edge[11]=nose;
        if(!p.neon) {
            const auto centre=pose.point(10,side*3);
            for(int j=1;j<12;++j)
                p.fill(centre,edge[j-1],edge[j],reef::mix(rgb(21,74,131),rgb(69,184,203),j*18));
            p.fill(centre,nose,root,rgb(21,74,131));
        }
        // Subdivide the long edges once. Keep a distinct tip and mouth.
        for(int j=1;j<12;++j) {
            const auto c=p.neon||j<=3?rim:light;
            Point from=edge[j-1],to=edge[j];
            if(j>=2 && j<=7) {
                const Point before=j==4?from:edge[j-2],after=j==3?to:edge[j+1];
                const Point mid{(9*(from.x+to.x)-before.x-after.x)*.0625f,
                                (9*(from.y+to.y)-before.y-after.y)*.0625f};
                p.stroke(from,mid,c,1.12f);
                from=mid;
            }
            p.stroke(from,to,c,1.12f);
        }
        // Hide the back markings edge-on rather than stacking them on the rim.
        if(pose.fold<.97f) {
            const float lift=std::min(1.f,pose.span(side,2)*.094f);
            trace(p,contours::wing,tones,[&](float u,float v){return pose.point(u,-side*v*lift);});
            if(!p.neon) {
                const auto eye=pose.point(15,side*3);
                p.a.pen.drawSubpixel(eye.x,eye.y,ice);
            }
        }
    }
    p.stroke(root,nose,light,.9f);
}
inline void outlineJelly(const Pen& p,float phase,Color rim,Color light) {
    const float pulse=.5f+.5f*std::sin(phase),wide=1-.18f*pulse;
    const Color tones[]={rim,light,ice,reef::mix(violet,blue,128)};
    for(int strand=-2;strand<=2;++strand) {
        auto prev=p.at(strand*3*wide,-1);
        for(int j=1;j<=8;++j){
            float f=j*.125f;
            const float dx=(.6f+f)*2.1f*std::sin(phase-7*f+strand*.8f)-p.turn*4*f;
            const auto next=p.at(strand*3*wide+dx,-1+f*(22-std::abs(strand)*2-2*pulse));
            p.stroke(prev,next,strand%2?light:rim,strand%2?.95f:.79f);prev=next;
        }
    }
    trace(p,contours::bell,tones,[&](float u,float v){return p.at(u*wide,v*(1+.27f*pulse));});
}
inline void outlineReefFish(const Pen& p,int kind,float phase,Color rim,Color light,float heading) {
    const bool clown=kind==2||kind==6;
    const float beat=std::sin(phase),s=p.turn,face=1-std::abs(s),bend=(1-s*s)*heading;
    const Color tones[]={rim,light,clown?cyan:gold,clown?gold:blue};
    const auto point=[&](float u,float v){
        const float f=std::max(0.f,-u/26);
        return p.at(u*s+bend*(u*u*.017f-3.2f)+face*v*.34f,
                    v+f*f*beat*3.5f+face*u*.34f);
    };
    if(clown) trace(p,contours::stripe,tones,point);
    else trace(p,contours::reef,tones,point);
    const auto eye=point(17,-2);p.a.pen.drawSubpixel(eye.x,eye.y,ice);
}
inline void jelly(const Pen& p,float phase,Color rim,Color light) {
    // The bell squeezes inward and rises. The oral arms follow with lag.
    const float pulse=.5f+.5f*std::sin(phase),r=13-3*pulse,y=-2-3*pulse;
    for(int i=-2;i<=2;++i) {
        auto pt=p.at(i*3,y);
        for(int j=1;j<=7;++j) {
            const float f=j/7.f;
            const auto next=p.at(i*3+f*(3.1f*std::sin(phase-5*f+i)-4*p.turn),
                                 y+f*(23-2*std::abs(i)+2*std::cos(phase+i)));
            p.stroke(pt,next,i%2?light:rim,i%2?1.f:.75f);pt=next;
        }
    }
    const auto base=p.at(0,y);
    // Equally spaced samples on a semicircle. No per-vertex trig on the LCD.
    constexpr float arch[]={0,.258819f,.5f,.707107f,.866025f,.965926f,1.f};
    Point prev=p.at(-r,y),lip=prev;
    for(int i=1;i<=12;++i) {
        const float u=(i<6?-r:r)*arch[std::abs(6-i)],d=arch[std::min(i,12-i)];
        const auto next=p.at(u,y-d*(10+4*pulse));
        const auto lower=p.at(u,y+(i%2?2.7f:1.f)*d);
        p.fill(prev,next,base,p.neon?rgb(26,15,58):rgb(137,100,200));
        p.stroke(prev,next,light,1.15f);p.stroke(lip,lower,rim,.85f);
        if(i==4 || i==8) p.stroke(next,p.at(u*.48f,y+1),pink,.8f);
        prev=next;lip=lower;
    }
    for(int i=-2;i<=2;++i) p.spot(i*3,y-3-i%2,ice);
}
inline void fish(const Pen& p,int kind,float phase,Color rim,Color light,float heading,Point lip) {
    const float h=fishDepths[kind],front=mouthProfiles[kind].reach;
    const float flap=std::sin(phase),s=p.turn,face=1-std::abs(s),bend=(1-s*s)*heading;
    const auto point=[&](float u,float v) {
        const float f=std::max(0.f,-u/26);
        return p.at(u*s+bend*(u*u*.017f-3.2f)+face*v*.34f,
                    v+f*f*flap*3.5f+face*u*.34f);
    };
    const auto caudal=point(-14,0),nose=lip;
    const auto tailTop=point(-25+flap,-h*.8f),tailBase=point(-25+flap,h*.8f);
    p.stroke(caudal,tailTop,rim);p.stroke(caudal,tailBase,rim);
    p.stroke(tailTop,point(-22,0),light,.78f);p.stroke(point(-22,0),tailBase,light,.78f);
    const auto shape=[&](float f,int side){
        const float u=-15+f*(front+15);
        return point(u,side*h*std::sin(f*3.141593f)+f*mouthProfiles[kind].height);
    };
    for(int sign:{-1,1}) {
        Point last=caudal;
        for(int i=1;i<=9;++i) {
            constexpr float profile[]={0,.34202f,.642788f,.866025f,.984808f};
            const float f=i/9.f;
            auto next=i==9?nose:point(-15+f*(front+15),sign*h*profile[std::min(i,9-i)]+f*mouthProfiles[kind].height);
            p.stroke(last,next,sign>0?rim:light);last=next;
        }
        if(kind==3 || kind==7) {
            auto tip=point(-10,sign*15.f);
            p.stroke(shape(.25f,sign),tip,rim);p.stroke(tip,shape(.67f,sign),rim);
        }
    }
    if(kind==2 || kind==6 || kind==3 || kind==7) {
        for(float f:{.21f,.48f,.72f}) {
            auto bend=point(-18+f*39,0);
            p.stroke(shape(f,-1),bend,ice);p.stroke(bend,shape(f,1),ice);
        }
    } else {
        for(int i=-1;i<=1;++i){
            auto b=point(0,i*h*.48f);
            p.stroke(point(-12,i*1.8f),b,i==0?gold:rim,.78f);
            p.stroke(b,point(11,i*h*.36f),i==0?gold:rim,.78f);
        }
    }
    p.stroke(point(8,1),point(2,5+flap),rim,.92f);
    const auto eye=point(15,-2);
    p.a.pen.drawSubpixel(eye.x,eye.y,prism::white);
}
inline void swimmer(Art& a,const Swimmer& m,const Animal& f,const Gene& g,bool neon,float jaw) {
    const int k=g.shape;
    const float span=Snout::width(f.growth,k)*(neon?Art::cyberScale:1.f);
    const float q=span*m.projection()/54.f;
    if(m.y+q*34+3<a.pen.top() || m.y-q*34-3>=a.pen.bottom()) return;
    constexpr Color colors[]={gold,cyan,rgb(255,144,72),gold,mint,violet,pink,ice,cyan,violet};
    static_assert(std::size(colors)==speciesCount);
    // Preserve depth without losing the luminous outline in the far plane.
    const auto rim=reef::mix(colors[k],ink,unsigned(m.z*(neon?34:86)));
    const auto light=reef::mix(rim,ice,108);
    const Pen p{a,m.x,m.y,q,m.turn,m.pitch*m.turn*(k==jellyKind?.24f:1.f),neon};
    const auto tip=Snout::at(m,span,k);
    if(k==mantaKind) ray(p,m.finPhase,rim,light,m.direction);
    else if(neon && k==jellyKind) outlineJelly(p,m.finPhase,rim,light);
    else if(neon && (k==0||k==1||k==2||k==6)) outlineReefFish(p,k,m.finPhase,rim,light,m.direction);
    else if(k==jellyKind) jelly(p,m.finPhase,rim,light);
    else fish(p,k,m.finPhase,rim,light,m.direction,{m.x+tip.dx,m.y+tip.dy});
    a.pen.drawSubpixel(m.x+tip.dx,m.y+tip.dy,light);
    if(jaw>.24f) a.pen.drawSubpixel(m.x+tip.dx,m.y+tip.dy+2*jaw,ice);
}
inline void rock(Art& a,int x,int y,int r,bool cave,float t=0) {
    const int h=cave?21:r*2/3+1;
    const auto tone=cave?rgb(16,36,66):r>8?rgb(45,130,197):rgb(93,142,185);
    for(int j=std::max(0,y-a.pen.bottom()+1);j<=std::min(h,y-a.pen.top());++j) {
        const int edge=r-(r-1)*j*j/(h*h);
        a.pen.fillRect(x-edge,y-j,2*edge+1,1,tone);
        a.pen.drawPixel(x-edge,y-j,blue,104);a.pen.drawPixel(x+edge,y-j,blue,104);
    }
    if(cave) {
        a.oval(x,y-5,9,7,ink);
        a.line(x-9,y-5,x-4,y-12,mint);a.line(x-4,y-12,x+4,y-12,mint);
        a.line(x+4,y-12,x+9,y-5,mint);
        for(int d:{-1,1}) {
            const float u=x+d*4+std::sin(t*1.5f+d),v=y-7+std::sin(t*2+d);
            a.line(u-2,v,u,v-1,cyan);a.line(u,v-1,u+2,v,mint);a.line(u+2,v,u-2,v,blue);
            a.line(u+2*d,v,u+3*d,v+1,cyan);
        }
    }
}
inline void coral(Art& a,int x,int y,float clock,int sign,Color color,float height=.53f) {
    const float sway=1.35f*std::sin(clock*.62f+sign);
    const Color tones[]={color,color,color,color};
    auto flat=a;flat.neon=false;
    const Pen pen{flat,float(x),float(y),height,1,0,false};
    trace(pen,contours::coral,tones,[&](float u,float v){
        return pen.at(u*sign-height*v*sway/65,v);
    });
}
inline void stones(Art& a,int margin) {
    if(a.pen.bottom()>190) {
        constexpr int stones[][2]={{33,15},{59,4},{80,8},{106,6},{135,12},{165,8},{195,15}};
        for(auto& stone:stones) rock(a,120+(stone[0]-120)*(120-margin)/120,203,stone[1],false);
    }
}
inline void bed(Art& a,float clock,int margin,bool cached=false) {
    if(a.pen.bottom()<128 || a.pen.top()>206) return;
    if(!cached) stones(a,margin);
    for(int d:{-1,1}) {
        const int x=120+d*(81-margin);
        if(a.pen.bottom()>128) coral(a,x,196,clock,d,d<0?rgb(103,175,247):rgb(157,166,255),d<0?.77f:1.f);
        for(int j=0;j<5;++j) {
            int root=x+d*(15+j*3);
            float u=root,v=200;
            for(int i=1;i<=6;++i) {
                float f=i/6.f,b=root+f*(5*std::sin(.83f*clock+j+i*.64f)-3*d);
                float h=200-f*(35+j*7);a.pen.drawLine(u,v,b,h,rgb(99,202,173),.98f);u=b;v=h;
            }
        }
    }
}
}
