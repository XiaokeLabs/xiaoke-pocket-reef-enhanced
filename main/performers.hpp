// SPDX-License-Identifier: MIT
#pragma once
#include "drawing.hpp"

namespace band::concert {
// A fixed drawing order and palette let the LAN canvas interpolate limbs,
// not cross-fade entire pictures. All coordinates are native LCD pixels.
enum Ink : uint8_t {
    InkBlue, Slate, Cloud, Cream, Gold, Sun, Rust, Tangerine,
    Red, Coral, Rose, Blush, Grape, Iris, Lilac, Ice,
    Blue, Lagoon, Teal, Turquoise, Mint, Lime, Plum, Wine,
    Ruby, Peach, Aqua, Snow, Shadow, Brass, Sand, Denim
};
inline constexpr Color palette[]={
    rgb(13,16,46),rgb(41,48,89),rgb(160,188,211),rgb(255,241,199),
    rgb(255,179,52),rgb(255,235,94),rgb(181,62,43),rgb(255,133,37),
    rgb(204,37,70),rgb(255,86,83),rgb(255,100,144),rgb(255,170,152),
    rgb(94,53,142),rgb(148,94,218),rgb(211,164,255),rgb(193,246,255),
    rgb(49,100,207),rgb(12,90,150),rgb(8,143,156),rgb(24,208,195),
    rgb(133,255,218),rgb(195,247,99),rgb(72,28,76),rgb(107,29,59),
    rgb(229,49,113),rgb(255,193,109),rgb(69,202,253),rgb(255,255,255),
    rgb(4,19,35),rgb(182,100,38),rgb(255,221,127),rgb(62,58,131)
};
static_assert(std::size(palette)==32);
enum Brush : uint8_t { Oval, Hair, Fine, Thin, Pen, Thick, Bold, Heavy };
inline constexpr float width[]={0,1,1.5f,2,3,4,5,7};
struct Stage {
    using Draw=void(*)(void*,Ink,Brush,float,float,float,float);
    void* context;
    Draw draw;
    void dot(float x,float y,float u,float v,Ink ink) const {draw(context,ink,Oval,x,y,u,v);}
    void line(float x,float y,float u,float v,Ink ink,Brush size=Thin) const {draw(context,ink,size,x,y,u,v);}
};
inline void lcd(void* ctx,Ink ink,Brush op,float x,float y,float a,float b) {
    auto& art=*static_cast<Art*>(ctx);
    auto& pen=art.pen;
    if(art.wire && (op!=Oval || (a>=3 && b>=3))) {
        if(op==Oval) art.oval(std::lround(x),std::lround(y),std::lround(a),std::lround(b),palette[ink]);
        else art.line(x,y,a,b,palette[ink],width[op]);
        return;
    }
    const Color color=palette[ink];
    if(op!=Oval) {
        const float radius=width[op]*.5f+1;
        if(std::max(y,b)+radius>=pen.top() && std::min(y,b)-radius<pen.bottom())
            pen.drawLine(x,y,a,b,color,width[op]);
        return;
    }
    if(y+b+1<pen.top() || y-b-1>=pen.bottom()) return;
    // Coverage along both axes keeps moving eyelids and finger tips visible.
    const int start=std::max(pen.top(),int(y-b)),end=std::min(pen.bottom(),int(y+b)+2);
    for(int j=start;j<end;++j) {
        const float dy=std::abs(j-y);
        if(dy>=b+.5f) continue;
        const float alpha=std::min(1.f,b+.5f-dy);
        const float v=std::min(dy,std::max(0.f,b-.35f))/b;
        const float dx=a*std::sqrt(1-v*v);
        const float l=x-dx+.5f,r=x+dx+.5f;
        const int lo=int(l),hi=int(r);
        const auto blend=[&](int px,float f){pen.drawPixel(px,j,color,unsigned(alpha*f*255+.5f));};
        if(lo==hi) {blend(lo,r-l);continue;}
        blend(lo,lo+1-l);blend(hi,r-hi);
        if(alpha==1) pen.fillRect(lo+1,j,hi-lo-1,1,color);
        else for(int i=lo+1;i<hi;++i) blend(i,1);
    }
}

struct Beat {
    float sway,weight,echo,breath,heel,blink;
    explicit Beat(int pose) {
        const float t=pose*(6.2831853f/512);
        sway=std::sin(t);weight=std::cos(t);
        echo=std::sin(t-.65f);
        breath=.5f-.5f*std::cos(2*t);
        heel=.5f-.5f*std::cos(2*t-.7f);
        blink=std::max(0.f,1-19*(1-std::cos(t-4.9f)));
    }
};

inline void eye(const Stage& p,float x,float y,float look,float blink) {
    const float h=5.9f-4.9f*blink;
    p.dot(x,y,4.65f,h+.85f,InkBlue);
    p.dot(x,y,4,h,Snow);
    p.dot(x+look,y+.4f,2.6f,h*.71f,InkBlue);
    p.dot(x+look-.75f,y-h*.32f,1.12f,1.16f-.85f*blink,Snow);
}
inline void boots(const Stage& p,float x,float hips,const Beat& b,Ink trim) {
    for(int d:{-1,1}) {
        const float toe=x+d*9,y=178-3.6f*std::max(0.f,b.sway*d);
        p.line(x+d*5,hips,toe,y-2,InkBlue,Heavy);
        p.line(x+d*5,hips,toe,y-2,Denim,Thick);
        p.dot(toe+d,y,7,4.2f,InkBlue);
        p.dot(toe+d,y-.85f,5.85f,2.9f,trim);
        p.line(toe-4,y+1.5f,toe+5,y+1.5f,Cream,Fine);
    }
}

// A little crooner in a blue dinner jacket. The bulb trails the head
// while the microphone follows the jaw and the free arm conducts.
inline void singer(const Stage& p,float x,const Beat& b) {
    const float hip=x+2*b.sway,y=164-3*b.breath;
    const float u=hip+2*b.echo,v=y-30-2*b.heel;
    p.dot(x,182,17,2.8f,Shadow);
    boots(p,x,y, b,Coral);
    const float wrist=hip-21+3*b.echo,hand=y-12-7*b.weight;
    p.line(hip-7,y-10,hip-16,y-4,InkBlue,Heavy);
    p.line(hip-7,y-10,hip-16,y-4,Blue,Bold);
    p.line(hip-16,y-4,wrist,hand,Blue,Bold);
    p.dot(wrist,hand,4.8f,4.1f,Teal);
    p.dot(wrist,hand-1,4,3.4f,Mint);
    p.line(wrist+1,hand-2,wrist+1-b.sway,hand-6,Mint,Pen);
    p.line(wrist-2,hand-1,wrist-4,hand-4,Mint,Pen);
    p.dot(hip,y-4,13,12.5f,InkBlue);
    p.dot(hip,y-5,12,11.5f,Blue);
    p.dot(hip+1,y-6,6.4f,10,Cream);
    for(int d:{-1,1}) {
        p.line(hip+d*9,y-10,hip+d*5,y+2,Aqua,Pen);
        p.dot(hip+d*3.6f,y-10,4.4f,3.3f,Coral);
    }
    p.dot(hip,y-10,2.3f,2.4f,Gold);
    p.dot(hip+1,y-3,1.35f,1.35f,InkBlue);
    p.dot(hip+1,y+1,1.2f,1.2f,InkBlue);

    // Curved photophore, fin ears and over-ear headphones.
    const float bulb=u+11+4*b.echo,top=v-27+b.weight*2;
    p.line(u-3,v-12,u-5,top+3,Turquoise,Pen);
    p.line(u-5,top+3,u+2,top,Turquoise,Pen);
    p.line(u-4,top+2,u+1,top,Mint,Hair);
    p.line(u+2,top,bulb,top+4,Turquoise,Pen);
    p.dot(bulb,top+5,5.7f,5.7f,Tangerine);
    p.dot(bulb,top+4,4.8f,4.8f,Sun);
    p.dot(bulb-1,top+3,2.3f,2.3f,Snow);
    p.dot(u,v-1,21,19,InkBlue);
    p.dot(u,v-1,19.8f,17.5f,Lilac);
    p.dot(u,v,19.8f,17,InkBlue);
    p.dot(u,v,18.5f,15.7f,Teal);
    p.dot(u,v-2,17.7f,13.9f,Turquoise);
    p.dot(u+1,v+4,16,10.4f,Mint);
    for(int d:{-1,1}) {
        const float ear=u+19*d;
        p.dot(ear,v,4.7f,8.5f,InkBlue);
        p.dot(ear+d,v-.55f,3.5f,7, Iris);
        p.line(ear+d*2,v-3,ear+d*2,v+2,Lilac,Thin);
        eye(p,u+1+7*d,v-2,.86f,b.blink);
        p.dot(u+1+12*d,v+4.2f,2.35f,1.3f,Rose);
        p.line(u+1+7*d,v-10,u+1+10*d,v-11,Teal,Fine);
    }
    p.dot(u-4,v-12,2.4f,1.2f,Ice);
    const float open=1.7f+3*b.breath;
    p.dot(u+2,v+7,5.3f,open,Wine);
    p.dot(u+2,v+7+open*.46f,3.25f,open*.44f,Rose);
    p.line(u,v+6-open*.5f,u+4,v+6-open*.5f,Cream,Hair);
    const float mx=u+10,my=v+10-b.breath*1.5f;
    p.line(hip+8,y-8,mx+9,my+12,InkBlue,Heavy);
    p.line(hip+8,y-8,mx+9,my+12,Blue,Bold);
    p.line(mx,my,mx+12,my+15,InkBlue,Bold);
    p.line(mx,my,mx+12,my+15,Cloud,Thin);
    p.dot(mx,my,5.6f,5.6f,InkBlue);
    p.dot(mx,my-.7f,4.5f,4.4f,Slate);
    p.line(mx-3,my+1,mx+2,my-3,Cloud,Fine);
    p.dot(mx+8,my+10,4.6f,4.1f,Teal);
    p.dot(mx+8,my+9,4,3.2f,Mint);
}

// A hermit crab in a marching tunic. The shell, torso and raised
// eyes arrive at different times. Each stick touches its drum on the beat.
inline void drummer(const Stage& p,const Beat& b) {
    const float u=120+2*b.echo,v=130-3.6f*b.heel,h=158-2*b.breath;
    p.dot(120,182,28,2.8f,Shadow);
    p.dot(u-3,v+2,22,23,InkBlue);
    p.dot(u-3,v+2,20.7f,21.6f,Grape);
    p.dot(u-6,v-6,14,12,Iris);
    p.dot(u-6,v-7,10,8,Lilac);
    p.dot(u-5,v-6,8,6,Grape);
    p.dot(u-6,v-6,4,3.5f,Lilac);
    p.dot(u-7,v-16,6,4.2f,Lilac);
    p.dot(u-7,v-16,3.6f,2.5f,Grape);
    p.dot(120,h,13,15,InkBlue);
    p.dot(120,h-1,11.8f,13,Ruby);
    for(int i=0;i<3;i++) {
        p.line(115,h+i*4,125,h+i*4,Gold,Fine);
        for(int d:{-1,1}) p.dot(120+5*d,h+4*i,1.45f,1.45f,Cream);
    }
    p.dot(u,v+7,20.8f,14.5f,InkBlue);
    p.dot(u,v+7,19.5f,13.3f,Red);
    p.dot(u,v+4,18.5f,12.5f,Coral);
    p.dot(u,v+12,13.5f,6.3f,Peach);
    p.dot(u,v+11,6.2f,4-.8f*b.weight,Wine);
    p.dot(u,v+12.5f,3.8f,1.8f,Rose);
    p.line(u-4,v+9,u+4,v+9,Cream,Fine);
    for(int d:{-1,1}){
        const float eyeX=u+d*8,eyeY=v-4+d*1.1f*b.sway;
        p.dot(eyeX,eyeY,7.8f,9.2f,Wine);
        p.dot(eyeX,eyeY,6.9f,8.3f,Tangerine);
        eye(p,eyeX,eyeY+.5f,-b.weight,std::max(0.f,1-20*(1-b.sway)));
        p.dot(u+d*13,v+7,3,1.6f,Blush);

        // Drum hardware stays planted as the arms extend.
        const float x=120+d*16;
        const float lift=(1-d*b.weight)*.5f;
        const float rise=lift*(2-lift),hit=1.05f*std::max(0.f,1-12*lift);
        p.dot(x,179,11.3f,3.8f,InkBlue);
        p.line(x-7,173,x+7,173,Lagoon,Heavy);
        p.line(x-8,176,x+8,176,Teal,Bold);
        for(int i:{-6,0,6}) p.line(x+i,169,x+i+1,177,Mint,Fine);
        p.line(x-8,179,x+8,179,Gold,Thin);
        p.dot(x,168+hit,12,4.8f,InkBlue);
        p.dot(x,168+hit,11,3.65f,Gold);
        p.dot(x,167+hit,9.6f,2.7f,Cream);
        const float wrist=x+d*(-.8f+1.5f*rise),y=150-5*rise;
        const float angle=.36f+2.13f*rise;
        const float tip=wrist+d*16*std::sin(angle),level=y+16*std::cos(angle);
        p.line(120+d*8,h-5,wrist+d*3,y+4,InkBlue,Heavy);
        p.line(120+d*8,h-5,wrist+d*3,y+4,Red,Bold);
        p.line(wrist,y,tip,level,Wine,Thick);
        p.line(wrist,y,tip,level,Sand,Thin);
        p.dot(tip,level,2.5f,2.5f,Tangerine);
        p.dot(tip,level-.6f,1.95f,1.95f,Snow);
        // The two jaws close around the shaft and open on the rebound.
        const float gap=1.2f+rise*1.5f;
        p.dot(wrist,y,6.6f,6.5f,Wine);
        p.dot(wrist,y,5.9f,5.5f,Red);
        p.line(wrist,y,wrist-d*gap,y-5,Coral,Heavy);
        p.line(wrist+d*3,y,wrist+d*4,y-5-rise*2,Coral,Bold);
        p.line(wrist+d,y-1,wrist+d*1.2f,y-5,Wine,Fine);
        p.dot(wrist-d*gap,y-5,1.65f,1.1f,Blush);
    }
}

// The piper leans into the mouthpiece. The snout and both hands follow
// the same pipe angle. A curled tail swings behind the two planted feet.
inline void piper(const Stage& p,float x,const Beat& b) {
    const float hip=x-1.6f*b.sway,h=164-2*b.heel;
    const float u=hip-2.3f*b.echo,v=h-33-2*b.breath;
    const float tail=hip+21-2*b.weight,curled=h+1-3*b.echo;
    p.dot(x,182,17,2.8f,Shadow);
    p.line(hip+7,h+2,tail-4,curled+6,Brass,Heavy);
    p.dot(tail,curled,9.5f,10.3f,Tangerine);
    p.dot(tail+1,curled-1,7.6f,8,Gold);
    p.dot(tail-1,curled,5.5f,6,Wine);
    p.dot(tail-2,curled+1,4,4,Peach);
    p.dot(tail,curled+1,1.9f,1.9f,Brass);
    boots(p,x,h, b,Turquoise);
    p.dot(hip,h-6,13.5f,14.8f,InkBlue);
    p.dot(hip,h-6,12.4f,13.5f,Grape);
    p.dot(hip+1,h-7,10.8f,11.4f,Iris);
    p.line(hip,h-14,hip+2,h+5,Lilac,Pen);
    for(int i=0;i<3;++i) p.dot(hip+2,h-5+4*i,1.55f,1.55f,Sun);
    p.line(hip-9,h-12,hip+7,h-14,Teal,Bold);
    p.line(hip-9,h-13,hip+6,h-15,Mint,Thin);
    // Three swept fins and a pearl pin.
    for(int i=0;i<3;++i){
        const float a=u+6+5*i,r=v-17+9*i;
        p.dot(a,r-1,8-i,8-i,Wine);
        p.dot(a,r-2,7-i,7-i,Ruby);
        p.line(a-2,r-5,a+2,r-6,Rose,Thin);
    }
    p.dot(u,v+1,17.9f,17,InkBlue);
    p.dot(u,v+1,16.7f,15.9f,Tangerine);
    p.dot(u-1,v-1,15.7f,14.2f,Gold);
    p.dot(u-2,v+4,14,10,Cream);
    p.dot(u+11,v-9,3.7f,3.7f,Sun);
    p.dot(u+10,v-10,1.65f,1.65f,Snow);
    const float blink=std::max(0.f,1-10*(1+b.weight));
    for(int d:{-1,1}) {
        const float a=u-3+d*6.5f;
        eye(p,a,v-1,-1,blink);
        p.line(a-3,v-8,a+1,v-9,Brass,Fine);
    }
    p.dot(u+8,v+6,3.6f,1.8f,Rose);
    const float mx=u-16,my=v+8;
    p.line(u-6,v+6,mx,my,Brass,Heavy);
    p.line(u-6,v+5,mx,my-1,Peach,Bold);
    p.dot(mx,my,3,4,Tangerine);
    p.dot(mx-1,my,1.7f,2.6f,Wine);
    const float slope=-.13f+.13f*b.sway;
    const auto tube=[&](float t){return mx+slope*t;};
    for(int i=0;i<2;++i) {
        const float y=my+15+i*9;
        p.line(hip+(i?-8:7),h-9+i*6,tube(y-my),y,InkBlue,Heavy);
        p.line(hip+(i?-8:7),h-9+i*6,tube(y-my),y,Iris,Bold);
    }
    p.line(mx,my+1,tube(35),my+35,InkBlue,Heavy);
    p.line(mx,my+1,tube(35),my+35,Turquoise,Bold);
    p.line(mx-1,my+2,tube(34)-1,my+34,Mint,Hair);
    for(int j:{6,31,35})p.line(tube(j)-3,my+j,tube(j)+3,my+j,Sun,Thin);
    p.dot(tube(36),my+36,4.8f,2,Gold);
    for(int i=0;i<2;++i){
        const int d=i?-1:1;
        const float t=13+i*10;
        p.dot(tube(t)+d*4,my+t+1,4,4,Tangerine);
        for(int j:{0,4}){
            const float hole=t+j,press=1+d*(j?b.weight:b.echo);
            p.dot(tube(hole),my+hole,1.3f,1.3f,InkBlue);
            p.line(tube(hole)+d*4,my+hole,tube(hole)+d*press*1.9f,my+hole-.6f*press,Peach,Pen);
        }
    }
}

// Single silhouettes for small screens. Keep the normal beat and
// handedness but omit the repeated highlight, shadow and trim layers.
inline void outlineShow(const Stage& p,const Beat& b,int shift) {
    // Keep a fixed path order so the phone can interpolate each gesture.
    auto arc=[&](float x,float y,float cx,float cy,float u,float v,Ink ink) {
        float px=x,py=y;
        for(int j=1;j<=4;++j) {
            const float t=j*.25f,s=1-t;
            const float xx=s*s*x+2*t*s*cx+t*t*u,yy=s*s*y+2*t*s*cy+t*t*v;
            p.line(px,py,xx,yy,ink,Fine);
            px=xx;py=yy;
        }
    };
    // The angler's lure trails its head as it takes a breath.
    const float x=46+shift+3*b.sway,y=143-4*b.breath;
    arc(x-4,y-15,x-2,y-30,x+12+4*b.echo,y-21,Mint);
    p.dot(x+12+4*b.echo,y-21,3,3,Sun);
    p.dot(x,y,18,16,Turquoise);
    for(int d:{-1,1}) {
        const float ex=x+6*d+b.echo,ey=y-4+d*b.echo;
        const float shut=d<0?b.blink:0;
        p.dot(ex,ey,5.5f,6-5*shut,Ice);
        p.dot(ex+1.4f*b.weight,ey,1.8f,2-shut,Aqua);
        const float kick=std::max(0.f,d*b.echo),foot=x+10*d+3*d*kick,sole=180-6*kick;
        p.line(x+9*d,y+14,x+7*d,y+25,Mint);
        arc(x+7*d,y+25,x+4*d,y+31,foot,sole,Mint);
        p.line(foot-d,sole,foot+4*d,sole-kick,Aqua);
    }
    p.line(x-7,y+25,x+7,y+25,Aqua);
    arc(x-8,y+4,x,y+7-4*b.heel,x+8,y+3,Ice);
    arc(x-8,y+4,x,y+11+8*b.heel,x+8,y+3,Sun);
    const float hand=y+6-8*b.sway;
    arc(x-11,y+13,x-26,y+23,x-26,hand,Turquoise);
    p.line(x-26,hand,x-29,hand-3,Mint);p.line(x-26,hand,x-25,hand-4,Mint);
    arc(x+11,y+13,x+20,y+20,x+18,y+11,Mint);
    p.line(x+18,y+11,x+13,y+6,Ice);p.dot(x+13,y+6,3,3,Aqua);

    // Alternating mallets. The crab's eyestalks bob just after impact.
    const float head=147-3*b.heel;
    p.dot(120,head,16,11,Rose);
    arc(114,head,119,head+7+3*b.heel,126,head-1,Ice);
    for(int d:{-1,1}) {
        const float ex=120+7*d+b.echo,ey=head-14+2*d*b.sway;
        p.line(120+5*d,head-5,ex,ey,Rose);
        p.dot(ex,ey,5,5,Ice);p.dot(ex+1.5f*b.weight,ey+1,1.6f,1.6f,Aqua);
        const float up=.5f+.5f*d*b.weight,lift=1-up*up;
        const float a=120+d*22,v=150-11*lift,angle=2.83f*lift;
        arc(120+d*15,head+2,a,head+12,a,v,Rose);
        p.line(a,v,a-3*d,v-3,Rose);p.line(a,v,a+3*d,v-3,Rose);
        p.line(a,v,a+d*13*std::sin(angle),v+13*std::cos(angle),Sun);
        p.line(a-8,163,a+8,163,Aqua);p.line(a,164,a,180,Blue);
        p.line(a-6,164,a-5,168,Aqua);p.line(a-5,168,a+5,168,Aqua);p.line(a+5,168,a+6,164,Aqua);
    }
    p.dot(120,170,12,12,Aqua);p.dot(120,170,2,2,Lilac);

    // A long snout and an indignant look above the seahorse's curled tail.
    const float z=192-shift-3*b.echo,h=141-4*b.heel;
    for(int d:{-1,1}) arc(z+9,h-10,z+17,h-12,z+20,h-11+6*d,Rose);
    p.dot(z,h,15,14,Gold);
    for(int d:{-1,1}) {
        const float u=z+5*d;
        p.dot(u,h-3,4.5f,4.5f,Ice);
        p.line(u-4,h-4,u+4,h-4,Gold);
        p.dot(u+b.sway,h-2,1.4f,1.4f,Aqua);
        arc(z+6*d,h+13,z+10*d,h+20,z+4*d,h+27,Gold);
    }
    arc(z-4,h+27,z-6,h+43,z+10,h+38,Gold);
    arc(z+10,h+38,z+18,h+29,z+6,h+31,Gold);
    p.line(z+6,h+31,z+7,h+34,Gold);
    const float tip=z-17+4*b.sway;
    p.line(z-3,h+5,z-13,h+8,Sun);
    p.line(z-13,h+8,tip,h+35,Mint);p.line(tip-4,h+34,tip+4,h+36,Mint);
    for(int d:{-1,1}) {
        const float grip=15+3*d;
        arc(z+d*6,h+15,z+9*d,h+24,tip+(z-13-tip)*(35-grip)/27,h+grip,Ice);
    }
}
inline void perform(const Stage& stage,int pose,int shift=0,bool outline=false) {
    const Beat beat(pose);
    if(outline) {outlineShow(stage,beat,shift);return;}
    singer(stage,48+shift,beat);
    drummer(stage,beat);
    piper(stage,189-shift,beat);
}
}
namespace band {
inline void dancers(Art& art,int pose,int shift=0,bool outline=false) {
    if(art.pen.bottom()<=91 || art.pen.top()>=186) return;
    concert::perform({&art,concert::lcd},pose,shift,outline);
}
}
