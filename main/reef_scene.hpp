#pragma once
#include "drawing.hpp"
#include "reef_plates.hpp"
#include "luminous.hpp"
#include "tank.hpp"

namespace band {
inline void seabed(Art& a,Color shade,unsigned opacity) {
    // Row-major runs cover the lower water and sand from y=116 through 208.
    if(a.pen.bottom()<=116 || a.pen.top()>=209) return;
    // Recolour the small palette once, not every gravel run. Skip runs
    // outside the current strip even on the reflected display.
    Color tones[std::size(plates::bedPalette)];
    const Color* palette=plates::bedPalette;
    if(opacity) {
        for(size_t k=0;k<std::size(tones);++k) tones[k]=reef::mix(palette[k],shade,opacity);
        palette=tones;
    }
    int offset=116*reef::W;
    for(size_t i=0;i<std::size(plates::seabed) && offset<a.pen.bottom()*reef::W;i+=2) {
        if(offset+plates::seabed[i]>a.pen.top()*reef::W)
            a.pen.fillRun(offset,plates::seabed[i],palette[plates::seabed[i+1]]);
        offset+=plates::seabed[i];
    }
}

// A minnow is drawn at its final pixel size. Project the long axis through
// zero as it turns, keeping the body round and the fork behind the fish.
inline void minnow(Art& a,float x,float y,const Tank::Minnow& m,int age,int slot,float scale=1,float fold=1) {
    auto& pen=a.pen;
    if(scale<=.001f || y+14<pen.top() || y-14>=pen.bottom()) return;
    struct Colours {Color back,side,belly,fin;};
    constexpr Colours colours[]={
        {rgb(28,119,147),rgb(55,214,207),rgb(197,248,220),rgb(102,237,193)},
        {rgb(191,90,44),rgb(250,171,54),rgb(255,234,164),rgb(255,142,76)},
        {rgb(59,83,173),rgb(105,165,253),rgb(196,235,255),rgb(144,190,255)},
        {rgb(177,57,89),rgb(250,117,130),rgb(255,207,173),rgb(255,160,112)}
    };
    auto ink=colours[slot%4];
    if(a.neon) {
        constexpr Color edge[]={luminous::cyan,luminous::gold,luminous::violet,luminous::pink};
        ink={edge[slot%4],rgb(9,26,53),luminous::ice,edge[slot%4]};
    }
    for(auto c:{&ink.back,&ink.side,&ink.belly,&ink.fin})
        *c=reef::mix(*c,rgb(6,38,59),unsigned(m.z*(a.neon?34:80)));
    const float size=m.scale(age)*scale*a.animalScale(),height=size*fold;
    const float yaw=m.turn(),flex=1-yaw*yaw,curl=flex*m.direction;
    const float turn=yaw+.35f*curl,ax=size*turn;
    const float front=1-std::abs(turn),spread=front*size;
    const float tilt=std::clamp(m.vy/42.f,-.39f,.39f);
    const float power=.28f+.72f*m.effort();
    const float stroke=std::sin(m.phase)*power,fan=std::cos(m.phase);
    const float root=x+size*(-4.3f*yaw+.9f*curl),base=y+height*(.47f*fan*power-4.3f*tilt-flex);
    const float joint=x+size*(-6.7f*yaw+2.2f*curl);
    const float tail=x+size*(-(10.3f-.9f*stroke*stroke)*yaw+4.8f*curl);
    const float wave=y+height*((1.35f*stroke-9*tilt)*std::abs(yaw)-4.4f*flex);
    const float hinge=(base+wave)*.5f+.52f*height*fan*power;
    pen.drawLine(root,base,joint,hinge,ink.side,2*height);
    for(int side:{-1,1}) {
        if(front>.02f) pen.drawLine(x+side*size,y+.5f*height,x+side*5.6f*spread,
            y+height*(1.5f+.55f*fan),ink.fin,1.4f*height,unsigned(front*222));
        pen.drawLine(joint,hinge,tail,wave+side*height*(1-.48f*flex)*(3+.4f*fan),ink.fin,1.5f*height,217);
        pen.drawLine(root,base,tail+1.8f*yaw*size,wave+side*height*1.1f,ink.fin,1.3f*height,163);
    }
    pen.drawLine(x-2.4f*ax,y-(4.1f+2*tilt)*height,x+ax,y-2*height,ink.fin,1.45f*height,190);
    pen.drawLine(x-3.3f*ax,y+(3.4f-3*tilt)*height,x-ax,y+2*height,ink.fin,1.25f*height,168);

    const float rx=5.55f*size*std::sqrt(.18f+.82f*turn*turn),ry=3.25f*height;
    if(a.neon) {
        const float lean=rx*tilt*turn*fold;
        for(int d:{-1,1}) {
            pen.glowLine(x-rx,y-lean,x,y+ry*d,ink.back,.72f);
            pen.glowLine(x,y+ry*d,x+rx,y+lean,d>0?ink.fin:ink.belly,.72f);
        }
        pen.drawSubpixel(x+3*ax,y+3*ax*tilt*fold,ink.belly);
        return;
    }
    for(int px=int(x-rx);px<=x+rx+1;++px) {
        const float u=(px-x)/rx,mid=y+(px-x)*tilt*turn*fold;
        const float span=ry*std::sqrt(std::max(0.f,1-u*u));
        for(int py=int(mid-span);py<=mid+span+1;++py) {
            const float v=(py-mid)/ry;
            const float coverage=std::clamp(.5f+(1-u*u-v*v)*ry*.55f,0.f,1.f);
            if(!coverage) continue;
            Color c=v<-.1f?reef::mix(ink.side,ink.back,unsigned(std::min(1.f,-v-.1f)*226)):
                                  reef::mix(ink.side,ink.belly,unsigned(std::min(1.f,v+.1f)*247));
            const float rim=std::min(1.f,u*u+(v+.24f)*(v+.24f));
            c=reef::mix(c,ink.back,unsigned(rim*rim*148));
            pen.drawPixel(px,py,c,unsigned(coverage*255));
        }
    }
    pen.drawLine(x-3*ax,y-(.8f+3*tilt)*height,x+.6f*ax,y-.85f*height,ink.belly,.8f*height,190);
    pen.drawLine(x+.4f*ax,y+.4f*height,x-1.9f*ax,y+(1.55f+.55f*fan-2*tilt)*height,ink.back,1.25f*height,199);
    const float level=y+height*(3*tilt*std::abs(turn)-.45f);
    for(int side:{-1,1}) {
        const float visibility=std::clamp(1+side*turn*2.8f,0.f,1.f);
        if(!visibility) continue;
        const float eye=x+3.05f*ax+side*1.38f*spread;
        pen.drawLine(eye,level,eye,level,rgb(8,29,52),1.94f*height,unsigned(255*visibility));
        pen.drawSubpixel(eye+.34f*ax,level-.53f*height,ink.belly,unsigned(129*visibility));
    }
}

// The dark arch is the same opening used for hiding and hatching.
inline void nurseryCave(Art& a,int x,int y,float t) {
    a.oval(x,y-1,21,4,rgb(19,38,55));
    a.oval(x,y-7,19,11,rgb(36,62,78));
    a.oval(x-2,y-13,14,8,rgb(54,89,105));
    a.tri(x-14,y-13,x-4,y-23,x+9,y-18,rgb(79,122,133));
    a.line(x-12,y-15,x-5,y-22,rgb(148,193,189),1.5f);
    a.line(x-4,y-22,x+6,y-19,rgb(114,169,168),1.6f);
    a.oval(x,y-7,11,9,rgb(21,47,60));
    a.oval(x,y-7,10,8,rgb(4,18,30));
    for(int d:{-1,1}) {
        const int u=x+d*15;
        a.oval(u,y-5,5,6,rgb(46,78,94));
        a.line(u-3*d,y-9,u+d,y-11,rgb(95,144,154),1.6f);
        a.line(u+d,y-10,u+3*d,y-6,rgb(74,112,128));
        a.oval(u+d*3,y-1,4,2,rgb(65,99,106));
        a.line(u+d,y-2,u+4*d,y-3,rgb(115,162,147));
        // The breeding pair remains behind the opening.
        const int fx=x+d*4+int(std::sin(t*1.5f+d)*1.8f),fy=y-10+int(std::sin(t*2+d)*1.2f);
        const auto scales=d<0?rgb(65,148,144):rgb(90,131,179);
        a.tri(fx+d,fy,fx+4*d,fy-2,fx+4*d,fy+2,scales);
        a.oval(fx,fy,2,1,scales);
        a.rect(fx-d,fy,1,1,rgb(185,220,208));
    }
    a.line(x-8,y-2,x+7,y-2,rgb(65,93,93),1.4f);
    a.oval(x-11,y-16,3,1,rgb(45,147,116));
    a.line(x-11,y-16,x-15,y-20,rgb(83,189,144),1.5f);
    a.line(x-10,y-16,x-9,y-20,rgb(116,194,137));
}
// Painter order. A clump spans several planes, but each shoot, stone
// and shelf is emitted exactly once, even on low-memory strip displays.
enum class ReefLayer {Back, Rocks, Front};
inline void landscape(Art& a,const Tank& tank,int margin,int lift,ReefLayer layer,bool round=false) {
    const auto& e=tank.eco;
    const float t=tank.elapsed;
    constexpr Color accents[]={rgb(67,220,170),rgb(249,143,111),rgb(107,189,255),rgb(207,150,255)};
    const Color accent=accents[e.palette()];
    for(int id=0;id<8;++id) {
        const int slot=id>=6?id-3:id;
        const bool plant=id<3 || id>=6;
        if(layer!=(plant?ReefLayer::Back:ReefLayer::Rocks)) continue;
        if(plant && (tank.carrying(slot) || !tank.planted(slot) || Garden::floating(tank.species(slot)) || Garden::attached(tank.species(slot)))) continue;
        const auto item=plant?tank.location(slot):e.places[id];
        if(item.y>=193 || a.pen.bottom()<=item.y-4 || a.pen.top()>202) continue;
        int x=placeX(item,margin,round),y=item.y;
        // A raised object sits on a stone shelf, with its base on the sand.
        int rx=std::min(24,12+(199-y)/3);
        a.tri(x-rx,200,x-8,y,x+rx,200,rgb(28,54,74));
        a.tri(x-8,y,x+10,y,x+rx,200,rgb(41,73,87));
        a.line(x-8,y,x+10,y,rgb(78,114,129),3);
        a.line(x+2,y+4,x+8,y+4,rgb(62,95,108),2);
    }
    for(int id=0;id<8;++id) {
        const int z=id>=6?id-3:id;
        const bool decor=id>=3 && id<6;
        if(!decor && (!tank.planted(z) || tank.carrying(z))) continue;
        auto item=decor?e.places[z]:tank.location(z);int x=placeX(item,margin,round),y=item.y;
        if(decor) {
            if(layer!=ReefLayer::Rocks || a.pen.bottom()<=y-52 || a.pen.top()>y+26) continue;
            if(a.neon) {
                if(z==3) luminous::rock(a,x,y,18,tank.lagoon.shoal.enabled,t);
                else if(z==4) luminous::coral(a,x,y,t,-1,luminous::violet);
                else for(int j=-3;j<=3;++j) a.line(x,y,x+3*j,y-10+std::abs(j),j%2?luminous::pink:luminous::ice);
                continue;
            }
            if(z==3 && tank.lagoon.shoal.enabled) nurseryCave(a,x,y,t);
            else if(z==3) {
                for(int j=-1;j<=1;++j) {
                    int px=x+8*j,h=j==0?10:6;
                    a.oval(px,y-2,9,h,rgb(48,87,105));
                    a.line(px-4,y-h,px+2,y-h-1,rgb(123,173,187),2);
                }
            } else if(z==4) {
                for(int j=-2;j<=2;++j) {
                    int px=x+j*5,height=15+(j*j+3*j+7)%11;
                    a.line(x,y,px,y-height,rgb(240,115,114),2.5f);
                    a.line(px,y-height,px+3,y-height-5,prism::rose,1.7f);
                }
            } else {
                for(int j=-3;j<=3;++j) a.line(x,y,x+3*j,y-9+std::abs(j),j%2?accent:prism::peach,2.5f);
                a.oval(x,y-6,3,3,prism::white);
            }
            continue;
        }
        const auto& plant=tank.root(z);
        const int growth=tank.growth(z),kind=tank.species(z);
        if(Garden::floating(kind) || Garden::low(kind) || !plant.shoots) {
            if(layer!=(Garden::attached(kind)?ReefLayer::Rocks:ReefLayer::Front)) continue;
        }
        const Color wireLeaf=kind==6&&tank.illuminated&&plant.shade<7?luminous::pink:
            tank.care.decor==1?luminous::violet:tank.care.decor==2?luminous::cyan:luminous::mint;
        const Color leaf=a.neon?wireLeaf:kind==6 && tank.illuminated && plant.shade<7?rgb(219,85,96):tank.care.decor==1?rgb(164,105,184):tank.care.decor==2?rgb(76,176,187):rgb(66,156,104);
        const Color tip=reef::mix(leaf,accent,145);
        const Color rootColor=reef::mix(leaf,rgb(9,41,50),156);
        if(Garden::floating(kind)) {
            const int surface=margin+lift+int(tank.water.surface(x))+5;
            if(kind==9) a.line(x,y,x+3,surface,rootColor,1.1f);
            if(!plant.shoots) {a.oval(x,surface,3,1,rootColor);continue;}
            for(int j=0;j<2+growth/6;++j) {
                const int u=x+(j%2?1:-1)*(j/2)*3;
                const int v=surface+int(2*std::sin(t*1.5f+j));
                a.line(u,v,u+1,v+3+j%6,rootColor);
                if(a.neon) {
                    const int span=kind==9?6:3;
                    for(int d:{-1,1}) {a.line(u-span,v,u,v+2*d,leaf);a.line(u,v+2*d,u+span,v,tip);}
                } else {a.oval(u,v,kind==9?6:3,2,leaf);a.line(u-1,v-1,u+2,v-1,tip);}
            }
            if(tank.lagoon.garden.flowers&(1u<<z)) {
                for(int j=-2;j<=2;++j) a.line(x,surface,x+j*3,surface-6+std::abs(j),prism::rose,2);
                a.oval(x,surface-2,2,1,prism::lemon);
            }
            continue;
        }
        if(Garden::attached(kind)) y-=7;
        if(!plant.shoots) {
            a.oval(x,y,3,2,rgb(133,109,74));
            continue;
        }
        if(Garden::low(kind)) {
            if(a.pen.bottom()<=y-std::max(Garden::height(kind,growth)+3,36) || a.pen.top()>y+3) continue;
            const int radius=3+growth/5;
            for(int j=-radius;j<=radius;j+=2) {
                const int dy=Garden::height(kind,growth)-std::abs(j)/3;
                const float u=x+j+std::sin(t+j)*1.4f;
                a.line(x+j,y,u,y-dy,j%3?leaf:rootColor,1.6f);
                a.oval(int(u),y-dy,1,1,tip);
            }
            if(tank.illuminated && kind==11 && growth>35)
                a.pen.drawCircle(x,y-14-int(std::fmod(t*3,18.f)),1,prism::ice);
            continue;
        }
        for(int k=0;k<=plant.shoots;++k) {
            const auto plane=k%3==0?ReefLayer::Front:k%3==1?ReefLayer::Back:ReefLayer::Rocks;
            if(plane!=layer) continue;
            const int side=k%2?-1:1;
            const int root=x+side*((k+1)/2)*4;
            const int height=std::min(y-86,Garden::height(kind,growth)*(10-k)/10);
            // Include curled leaf tips, stem width and one predecessor row.
            if(a.pen.bottom()<=y-height-12 || a.pen.top()>y+4 || height<=0) continue;
            const float oscillation=std::sin(t*.72f+z*2-k*.74f+tank.water.heave);
            const float drift=tank.water.drift*(8+6*tank.water.strength);
            const auto stem=[&](float f) {
                return root+f*f*(side*(6+k)+drift+oscillation*(3+6*f))+1.5f*f*(1-f)*side;
            };
            if(a.neon) {
                const Color needle=plant.shade>6?luminous::gold:reef::mix(wireLeaf,luminous::ice,32*(k%3));
                float u=root,v=y;
                for(int j=1;j<=8;++j) {
                    const float f=j*.125f,w=stem(f)+2*std::sin(5*f+oscillation)*f,h=y-f*height;
                    a.pen.drawLine(u,v,w,h,needle,1.12f);
                    if(j>2) a.pen.drawLine(u+1.6f,v,w+1.6f,h,needle,.68f);
                    u=w;v=h;
                }
                continue;
            }
            const int begin=std::max(1,y-a.pen.bottom()-11);
            const int end=std::min(height,y-a.pen.top()+5);
            float previous=begin>1?stem(float(begin-1)/height):root;
            for(int j=begin;j<=end;++j) {
                const float f=float(j)/height,u=stem(f);
                const float width=plant.kind==2? .65f+2.65f*4*f*(1-f):1.35f-f*.65f;
                const Color green=reef::mix(rootColor,leaf,int(64+177*f));
                a.line(previous,y-j+1,u,y-j,green,width);
                if(plant.kind==2) {
                    a.pen.drawSubpixel(u-width*.35f,float(y-j),tip,unsigned(48+112*f));
                } else if(j%(kind==7?5:kind==10?9:7)==3 && j+3<height) {
                    const float ripple=std::sin(t*1.45f+z*1.3f-k*.74f-f*5+tank.water.heave);
                    for(int facing:{side,-side}) {
                        const float reach=(kind==5?9.5f:plant.kind==1?7.5f:5.6f)*(1-.55f*f);
                        const float leafX=u+facing*reach+oscillation*f+ripple*f;
                        const float leafY=y-j-(plant.kind==1?3:5)-(facing==side?0:2)+ripple*.9f*f;
                        const float belly=plant.kind==1?2.65f:1.65f;
                        a.tri(u,y-j,(u+leafX)*.5f,leafY+belly,leafX,leafY,green);
                        a.tri(u,y-j,(u+leafX)*.5f,leafY-belly,leafX,leafY,leaf);
                        a.line(u,y-j,leafX,leafY,tip,.55f);
                    }
                }
                previous=u;
            }
        }
        if(layer==ReefLayer::Front && plant.shade>6) a.line(x-3,y,x-8,y-10,rgb(173,125,73),1.5f);
    }
}

inline void bubbles(Art& a,float t,const Water& water,int margin,int height) {
    for(int i=0;i<18;++i) {
        const float rise=std::fmod(i*41+t*(8+i%4*1.8f),float(height));
        const int source=i%4==0?31+margin:205-margin;
        const float x=source+(i*17)%15-7+3*std::sin(rise*.066f+i)+water.drift*rise*.18f;
        const float y=191-rise;
        const int r=a.neon?2+i%3:i%7==0?3:1+i%2;
        a.pen.drawCircle(x,y,r,a.neon?rgb(111,199,255):r==1?rgb(49,111,139):rgb(45,120,153));
        a.pen.drawSubpixel(x-1,y-r,rgb(174,229,231),r==1?130:224);
        if(r>2) {
            a.pen.drawSubpixel(x-2,y-r+1,rgb(160,231,235),204);
            a.pen.drawSubpixel(x+1,y+r-1,rgb(86,184,205),185);
            a.pen.drawSubpixel(x+1,y-1,rgb(42,91,121),122);
        }
    }
}

struct FishOutline {
    float minX,minY,maxX,maxY;
};

inline FishOutline fishOutline(const Animal& fish,const Gene& gene,const Swimmer& pose,const Sketch* sketch,bool neon=false) {
    // Keep the full side profile as a horizontal anchor during a turn.
    // Otherwise the centre darts into the glass as the fish faces us.
    if(sketch) {
        const auto fit=sketch->fit(fish.growth);
        const float scale=fit.scale*pose.projection()*(neon?Art::cyberScale:1.f);
        const float tilt=pose.inkPitch(),height=scale*.66f*(1-.12f*pose.curl());
        FishOutline outline{100,100,-100,-100};
        for(unsigned i=0;i<sketch->size;++i) {
            const auto& point=sketch->path[i];
            const float dx=(point.x-fit.x)*scale;
            const float dy=(point.y-fit.y)*height+dx*tilt;
            const float radius=std::abs(dx)+1.6f;
            outline.minX=std::min(outline.minX,-radius);
            outline.maxX=std::max(outline.maxX,radius);
            outline.minY=std::min(outline.minY,dy-3.9f);
            outline.maxY=std::max(outline.maxY,dy+3.9f);
        }
        return outline;
    }
    if(neon || gene.shape>=mantaKind) {
        const float q=Snout::width(fish.growth,gene.shape)*pose.projection()*(neon?Art::cyberScale:1.f)/54.f;
        const bool jelly=gene.shape==jellyKind;
        const float x=(jelly?14.f:27.f)*q+1;
        const float y=(jelly?24.f:gene.shape==mantaKind?26.f:16.f)*q+std::abs(pose.pitch)*x*(jelly?.24f:1.f)+1;
        return {-x,-y,x,y};
    }
    const int tier=std::min(3,int(fish.growth)/25),index=gene.shape*4+tier;
    const auto& sprite=plates::fishPoses[index*plates::fishViews];
    const auto& fit=plates::fishFootprints[index];
    const float cx=(sprite.width-1)*.5f,cy=(sprite.height-1)*.5f;
    const float scale=pose.projection();
    const float left=(fit.left-cx)*scale-1,right=(fit.right-1-cx)*scale+1;
    const float u=std::clamp((std::abs(pose.turn)-.35f)/.14f,0.f,1.f);
    const float blend=u*u*(3-2*u);
    const float bothLow=std::min(left,-right),bothHigh=std::max(right,-left);
    const float low=bothLow+((pose.turn>=0?left:-right)-bothLow)*blend;
    const float high=bothHigh+((pose.turn>=0?right:-left)-bothHigh)*blend;
    const float pitch=pose.pitch*pose.turn;
    const float tiltLow=std::min(low*pitch,high*pitch),tiltHigh=std::max(low*pitch,high*pitch);
    const float flex=sprite.width*.061f*scale;
    return {low,(fit.top-cy)*scale-1+tiltLow-flex,high,(fit.bottom-1-cy)*scale+1+tiltHigh+flex};
}

inline float positionNearWall(float worldX,float projectedX,float scale,float left,float right) {
    constexpr float center=(Swimmer::leftWall+Swimmer::rightWall)*.5f;
    constexpr float span=(Swimmer::rightWall-Swimmer::leftWall)*.25f;
    const bool fromLeft=worldX<center;
    const float distance=std::max(0.f,fromLeft?worldX-Swimmer::leftWall:Swimmer::rightWall-worldX);
    if(distance>=span) return std::clamp(projectedX,left,right);
    // Ease to the wall, then join midwater at the unchanged speed. Limiting
    // the tangent keeps even wide or off-center drawings moving forward.
    const float wall=fromLeft?left:right;
    const float anchor=std::clamp(projectedX+(fromLeft?1:-1)*(span-distance)*scale,left,right);
    const float delta=anchor-wall;
    if(delta==0) return wall;
    const float t=distance/span,tangent=std::min(3.f,span*scale/std::abs(delta));
    return wall+delta*t*t*(3-tangent+(tangent-2)*t);
}

struct FishPixel {
    Color color=0;
    unsigned alpha=0;
};

inline FishPixel blendFish(FishPixel a,FishPixel b,unsigned weight) {
    if(!weight || (a.alpha==b.alpha && a.color==b.color)) return a;
    if(weight==255) return b;
    constexpr unsigned half=127;
    if(a.alpha==b.alpha) return {reef::mix(a.color,b.color,weight),a.alpha};
    if(!a.alpha) return {b.color,(b.alpha*weight+half)/255};
    if(!b.alpha) return {a.color,(a.alpha*(255-weight)+half)/255};
    const unsigned u=a.alpha*(255-weight),v=b.alpha*weight;
    return {reef::mix(a.color,b.color,v*255/(u+v)),(u+v+half)/255};
}

// One compressed vertical span at a time. All samples are native to
// this growth tier and the source stays in flash, including on strip LCDs.
struct FishColumn {
    const uint8_t *data=nullptr;
    int top=255,end=0;
    unsigned at(int row) const {return row>=top && row<end?data[row-top]:0;}
};

struct FishReader {
    const plates::Pose& pose;
    const uint8_t* cursor;
    FishReader(const plates::Pose& p,int step)
        :pose(p),cursor(plates::fishPixels+p.offset+((step<0)!=p.mirrored?p.bytes:0)) {}
    FishColumn read(int x,int step) {
        if(x<0 || x>=pose.width) return {};
        if(pose.mirrored) {x=pose.width-1-x;step=-step;}
        const int count=plates::fishColumns[pose.column+x];
        if(!count) return {};
        if(step<0) cursor-=count;
        const auto* data=cursor;
        if(step>0) cursor+=count;
        return {data+1,*data,*data+count-1};
    }
};

// One ventilatory cycle per fish, independent of the tail beat. A delayed
// operculum stroke follows the jaw and the throat contracts after a bite.
struct Ventilation {
    float jaw,vent,swallow;
    static float ease(float x) {
        const float u=std::clamp(x,0.f,1.f);
        return u*u*(3-2*u);
    }
    static Ventilation sample(float clock,unsigned id,float pellet,float intake) {
        // Keep breathing continuous over the scene clock wrap. A brief
        // inspiratory stroke is followed by a longer opercular release.
        const float phase=clock*(4.3f+.1f*((id*7)%9))+(id%23)*2.4f;
        const float inhale=.5f-.5f*std::cos(phase+.14f*std::sin(phase));
        const float flush=.5f-.5f*std::cos(phase-1.95f);
        const float bite=ease(intake/.29f)*ease((.76f-intake)/.32f);
        const float gulp=ease((intake-.35f)/.32f)*ease((1-intake)/.29f);
        const float feed=ease((pellet-.08f)/.22f)*ease((.43f-pellet)/.11f);
        const float jaw=.22f*inhale*(.45f+.55f*inhale);
        return {jaw+(1-jaw)*std::max(bite,.38f*feed),flush+(1-flush)*gulp,gulp+.28f*feed};
    }
};

// The prey travels behind the two lips, with the tail still beating outside
// the mouth. Transform its contact point after projecting the fish to the LCD.
inline void drawIntake(Art& a,const Swimmer& m,Snout lip,const Tank& tank,int hunter,float x,float y) {
    const auto& hunt=tank.hunts[hunter];
    const float u=hunt.intake;
    if(u>=.72f || (tank.care.fish[hunter].design && u>=.67f)) return;
    const float pull=Ventilation::ease((u-.15f)/.46f);
    const float align=Ventilation::ease(u/.23f);
    const auto& target=tank.school[hunt.prey];
    const int age=tank.lagoon.shoal.age[hunt.prey];
    const float size=target.scale(age)*a.animalScale();
    const float gap=tank.intakeGap(hunter,m)*a.animalScale();
    // Fold the fins into the inflow without shrinking a small hatchling.
    // Preserve most of the length until the tail has crossed the lip.
    const float fit=std::min(1.f,gap/(6.5f*size));
    const float squeeze=(1-fit)*Ventilation::ease((u-.08f)/.21f);
    const float length=1-.38f*squeeze;
    const float outside=std::clamp((x-m.x-lip.dx)*m.direction,0.f,size*target.extent(m.direction));
    const float inside=size*length*target.extent(-m.direction)+1.35f;
    const float offset=outside-(outside+inside)*pull;
    const float tip=m.x+lip.dx+offset*m.direction;
    const float drop=tank.care.fish[hunter].design?1.1f:
        .62f*mouthProfiles[tank.eco.genes[hunter].shape].gape*Snout::width(tank.state.stock[hunter].growth,tank.eco.genes[hunter].shape)*a.animalScale()*m.projection()/54.f;
    const float level=m.y+lip.dy+drop+offset*m.pitch;
    // First align the fry with the inflow. It disappears by travelling
    // behind the cheek, keeping its size until it reaches the lips.
    auto p=target;
    p.vy+=(m.pitch*42.f-p.vy)*align;
    const float vanish=(tank.care.fish[hunter].design || a.neon || tank.eco.genes[hunter].shape>=mantaKind)?1-Ventilation::ease((u-.32f)/.35f):1.f;
    minnow(a,x+(tip-x)*align,y+(level-y)*align,p,age,hunt.prey,length*vanish,(1-squeeze)/length);
}

inline void breathe(Art& a,const Swimmer& m,float width,Color skin,int kind,Ventilation v) {
    const float side=std::abs(m.turn),k=width*m.projection()/54.f;
    const float sign=m.turn==0?m.direction:(m.turn<0?-1.f:1.f);
    const float slope=m.pitch*m.turn;
    const Color dark=reef::mix(skin,rgb(13,13,34),202);
    const Color rim=reef::mix(skin,rgb(255,244,209),139);
    const auto& mouth=mouthProfiles[kind];
    const auto nose=Snout::at(m,width,kind);
    const float x=m.x+nose.dx,y=m.y+nose.dy;
    // Follow the local tangent of the curved head, including the part of
    // a turn where the nose faces us but the flank is still moving away.
    const float bend=.055f*mouth.reach*m.curl();
    const float tangent=m.turn*std::cos(bend)+m.direction*std::sqrt(m.curl())*std::sin(bend);
    const float profile=Ventilation::ease((std::abs(tangent)-.44f)*2.3f);
    const float jaw=v.jaw,lift=Ventilation::ease((jaw-.22f)/.78f);
    const float throat=(1.48f*lift+.68f*v.swallow)*mouth.gape;
    const float cx=x-k*tangent*(mouth.width-(.62f-.33f*mouth.fullness)*lift);
    const float cy=y+k*mouth.gape*(.58f*jaw+.22f*v.swallow)+(cx-x)*slope;
    // The atlas supplies the relaxed cheek. Inflate just the underside
    // during suction, preserving the round forehead and a continuous chin.
    if(profile>0 && throat>0) {
        const float jawX=x+k*tangent*((.66f-.44f*mouth.fullness)*lift-1.14f);
        const unsigned opacity=unsigned(profile*std::min(1.f,throat)*228);
        a.pen.drawLine(jawX,y-k*.18f,jawX,y+(.42f+throat)*k,skin,k*3.25f,opacity);
        const float root=x-k*tangent*4.4f;
        a.pen.drawLine(root,y+k*(1.55f+.53f*v.swallow)+(root-x)*slope,
                       jawX,y+k*(.83f+throat),skin,k*2.18f,opacity*4/5);
    }
    // The crease follows the local tangent. The inner corner stays soft
    // as it shortens and the lips form an oval around the incoming food.
    const float crease=k*tangent*mouth.width*.84f*(1-jaw);
    const float arc=k*mouth.curve*std::abs(tangent)*(1-jaw);
    const float span=k*.94f*mouth.gape*jaw*jaw;
    // Catch a little light on the lower lip. At the smallest growth
    // tier the opening itself can be narrower than one display pixel.
    const float lower=cy+k*mouth.gape*(.72f+1.45f*jaw);
    a.pen.drawLine(cx-crease,lower-arc-crease*slope,cx+crease,lower+crease*slope,
                   rim,.83f,unsigned(28+80*std::min(1.f,jaw*3)));
    const Color lip=reef::mix(dark,rgb(86,36,58),123);
    a.pen.drawLine(cx-crease,cy-span-arc-crease*slope,
                   cx+crease,cy+span+crease*slope,lip,k*(.78f+1.11f*jaw*mouth.gape),unsigned(182+70*jaw));
    if(side<.52f) return;
    const float h=fishDepths[kind]*k;
    const float g=m.x+k*(11.75f*m.turn-4.6f*sign*std::sqrt(m.curl()));
    const float mid=m.y+(g-m.x)*slope+.45f*k*m.curl()*(11*m.curl()+4);
    const float edge=g-sign*k*(.8f+1.32f*v.vent);
    const float bottom=mid+h*.45f+k*v.swallow;
    const float visible=Ventilation::ease((side-.52f)*3.4f);
    const unsigned shade=unsigned(visible*(47+104*v.vent));
    const float shoulder=mid-.34f*h;
    const float half=(g+edge)*.5f;
    a.pen.drawLine(g,shoulder,half,mid-.21f*h,dark,.8f,shade);
    a.pen.drawLine(half,mid-.21f*h,edge,mid,dark,.88f+.32f*v.vent,shade);
    a.pen.drawLine(edge,mid,half,mid+.29f*h,dark,.91f+.35f*v.vent,shade);
    a.pen.drawLine(half,mid+.29f*h,g,bottom,dark,.79f,shade);
    a.pen.drawLine(edge+sign*k,mid,g+sign*.45f*k,bottom,rim,.85f,unsigned(visible*116));
    // Pectoral rays spread for braking and fold on the power stroke.
    const float fan=(.5f+.5f*std::sin(m.finPhase+.82f))*(1-.63f*m.effort());
    const float root=m.x+sign*7.8f*k,tip=root-sign*(5.3f+1.2f*fan)*k;
    const float end=mid+k*(4.1f+2.1f*fan)+(tip-g)*slope;
    a.pen.drawLine(root,mid+1.1f*k+(root-g)*slope,tip,end,rim,1.23f*k,unsigned(visible*136));
    a.pen.drawLine(tip,end,tip+sign*2.6f*k,end-.15f*k,rim,.91f*k,unsigned(visible*94));
}

inline void animal(Art& a,const Swimmer& m,const Animal& fish,const Gene& g,float clock=0,float intake=0) {
    if(g.shape>=mantaKind || a.neon) {
        const float range=Snout::width(fish.growth,g.shape)*a.animalScale()*.66f+3;
        if(m.y+range<a.pen.top() || m.y-range>=a.pen.bottom()) return;
        const auto breath=Ventilation::sample(clock,g.id,m.afterBite,intake);
        auto art=a;art.neon=false;
        luminous::swimmer(art,m,fish,g,a.neon,breath.jaw);
        return;
    }
    const int species=g.shape,tier=std::min(3,int(fish.growth)/25);
    const auto* views=plates::fishPoses+(species*4+tier)*plates::fishViews;
    const int width=views->width,height=views->height;
    // Inverse projection into the original atlas, never an enlarged
    // intermediate. The source column cursor still traverses flash once.
    const float scale=m.projection(),inverse=1.f/scale;
    const unsigned tint=unsigned(m.z*80);
    const float top=m.y-(height-1)*.5f*scale,skew=width*(std::abs(m.pitch)*.5f+.086f);
    if(top-skew>a.pen.bottom() || top+height+skew<a.pen.top()) return;
    const float swing=std::sin(m.finPhase),lag=std::cos(m.finPhase);
    const float side=std::min(1.f,std::abs(m.turn));
    // A turn is one continuous sweep. Keep the same mirror axis until
    // the tail has followed the head onto the new heading.
    const int step=m.direction<0?-1:1;
    const float angle=(1.f+step*std::clamp(m.turn,-1.f,1.f))*.5f*(plates::fishViews-1);
    const int pose=std::min(plates::fishViews-2,int(angle));
    const unsigned weight=unsigned((angle-pose)*255.f+.5f);
    const auto* palette=plates::fishPalette+species*64;
    const float half=(width-1)*.5f*scale,pitch=m.pitch*m.turn;
    const int base=int(std::floor(m.x-half)),endX=int(std::ceil(m.x+half));
    const float strength=.24f+.76f*m.effort();
    const float sign=m.turn<0?-1.f:1.f;
    const float recoil=width*side*strength*.057f*swing*swing;
    constexpr Color pigment[]={rgb(255,223,25),rgb(39,122,247),rgb(255,139,36),rgb(255,218,91),
                               rgb(86,223,216),rgb(187,87,255),rgb(255,89,74),rgb(124,209,239)};
    const auto rgba=[&](unsigned p)->FishPixel {return {palette[p&63],(p>>6)*85};};
    FishReader a0(views[pose],step),a1(views[pose+1],step);
    FishColumn prev0{},prev1{},next0{},next1{};
    int cursor=-1;
    for(int x=base;x<=endX;++x) {
        const float offset=(x-m.x)*inverse;
        // Keep the skull rigid through the eye, even at full effort.
        const float s=std::clamp(1.2f*(.28f-sign*offset/width),0.f,1.f);
        // A tail moving out of the image plane foreshortens. The inverse
        // projection remains monotone, so each flash column is read once.
        const float src=offset+(width-1)*.5f-sign*recoil*s*s*s;
        const int sampleX=int(std::ceil(src));
        while(cursor<sampleX && cursor<width) {
            ++cursor;
            const int u=step>0?cursor:width-1-cursor;
            prev0=next0;prev1=next1;
            next0=a0.read(u,step);next1=a1.read(u,step);
        }
        if(sampleX<0 || sampleX>width) continue;
        const unsigned fx=unsigned((sampleX-src)*255.f+.5f);
        const int first=std::min({prev0.top,prev1.top,next0.top,next1.top});
        const int last=std::max({prev0.end,prev1.end,next0.end,next1.end});
        if(last>0) {
            // Smooth progression from a quiet head to the caudal tip.
            const float t=1-s;
            const float wave=side*strength*s*s*.063f*((1-5*t*t)*swing+3.4f*t*s*lag);
            const float anchor=top+pitch*(x-m.x)+width*scale*wave;
            const int start=std::max(int(std::floor(anchor+first*scale)),a.pen.top());
            const int end=std::min(int(std::ceil(anchor+last*scale)),a.pen.bottom());
            const auto sample=[&](int row) {
                const auto texel=[&](const FishColumn& a0,const FishColumn& a1) {
                    const unsigned p=a0.at(row),q=a1.at(row);
                    return p==q?rgba(p):blendFish(rgba(p),rgba(q),weight);
                };
                const auto right=texel(next0,next1);
                return fx?blendFish(right,texel(prev0,prev1),fx):right;
            };
            int cached=-100;
            FishPixel previous{};
            for(int y=start;y<end;++y) {
                const float v=(y-anchor)*inverse;
                const int row=int(std::floor(v));
                const unsigned fy=unsigned((v-row)*255.f+.5f);
                const auto current=cached==row?previous:sample(row);
                previous=sample(row+1);cached=row+1;
                auto px=blendFish(current,previous,fy);
                if(!px.alpha) continue;
                const int column=int(src+.5f);
                const int markX=m.turn<0?width-1-column:column;
                if(g.mark && side>.3f && markX>width/3 && markX<width*3/4) {
                    const bool spot=g.mark==1?markX%9<2:g.mark==2?(markX%8<2 && row%6<2):std::abs(row-height/2)<=1;
                    px.color=reef::mix(px.color,pigment[g.pigment],unsigned(side*(spot?130:22)));
                }
                a.pen.drawPixel(x,y,reef::mix(px.color,rgb(6,38,59),tint),px.alpha);
            }
        }
    }
    breathe(a,m,width,reef::mix(fishSkin[species],rgb(6,38,59),tint),species,Ventilation::sample(clock,g.id,m.afterBite,intake));
}
}
