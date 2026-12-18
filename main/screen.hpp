#pragma once
#include "live.hpp"
#include "care_scene.hpp"
#include "performers.hpp"
#include "frame_cache.hpp"
#include <cstdio>
namespace band {
inline const char* skyName(Sky s,bool day) {
    switch(s) {case Sky::Clear:return day?"晴":"晴夜";case Sky::Cloud:return "多云";case Sky::Rain:return "雨";
    case Sky::Snow:return "雪";case Sky::Fog:return "雾";case Sky::Storm:return "雷雨";default:return "天气待更新";}
}
inline const char* cityName(int city,const NetworkView& net) {
    return city>=0 && city<cityCount?cities[city].name:(net.customName[0]?net.customName:"自定");
}
inline const char* lampName(int lamp) {return lamp==1?"常亮":lamp==2?"关闭":"自动";}
inline void cloud(Art& a,int x,int y,Color c) {
    a.oval(x-8,y,9,4,c);a.oval(x,y-3,8,6,c);a.oval(x+8,y,9,4,c);
}
inline void atmosphere(Art& a,const Climate& c,const char* city,const Tank& tank,int margin,bool showOutdoor) {
    const float t=tank.elapsed;
    const Water& water=tank.water;
    auto sky=c.weather.sky;
    auto top=sky==Sky::Clear && c.weather.day?prism::skyTop:prism::skyNight;
    if(a.neon) a.pen.fillRect(0,0,240,32,0);
    else for(int y=0;y<32;++y) a.rect(0,y,240,1,reef::mix(top,prism::horizon,y*4));
    if(sky==Sky::Clear || (sky==Sky::Unknown && !tank.day(c))) {
        int x=167,y=13;a.oval(x,y,7,7,tank.day(c)?prism::lemon:prism::white);
        if(tank.day(c)) a.oval(x,y,4,4,prism::white);
        if(!tank.day(c)) a.oval(x-3,y-3,6,6,top);
    } else if(sky!=Sky::Unknown) {
        for(int j=0;j<3;++j) cloud(a,118+j*45+int(std::sin(t*.18f+j)*7),8+j%2*4,prism::ice);
        if(sky==Sky::Rain || sky==Sky::Storm || sky==Sky::Snow) {
            for(int j=0;j<22;++j) {
                int y=(j*31+int(t*(sky==Sky::Snow?12:48)))%28;
                int x=(112+j*41+int(water.drift*y*.75f)+int(sky==Sky::Snow?std::sin(t+j)*3:0))%240;
                if(sky==Sky::Snow) {
                    a.oval(x,y,2,1,prism::white);
                    if(j%3==0) a.line(x,y-2,x,y+2,prism::white);
                } else a.line(x,y,x-2+int(water.drift*6),std::min(y+4,30),prism::ice,1.7f);
            }
        } else if (sky==Sky::Fog) {for(int j=0;j<4;++j)a.line(125+j*9,17+j*2,213-j*3,17+j*2,prism::mint);}
    }
    // Model the moving boundary on both sides of the old 32 px waterline.
    for(int x=margin;x<240-margin;++x) {
        const float surface=water.surface(x);
        const int y=int(std::floor(surface));
        if(y>31) a.rect(x,31,1,y-31,reef::mix(top,prism::horizon,124));
        else a.rect(x,y,1,33-y,prism::waterTop);
        a.rect(x,y+1,1,1+int(3*water.strength),reef::mix(rgb(15,70,86),rgb(47,153,167),int(water.strength*200)));
        a.pen.drawSubpixel(float(x),surface,a.neon?luminous::cyan:prism::surface);
        if(water.strength>.23f) {
            for(int band=1;band<=2;++band) {
                float crest=std::sin(x*.115f+band*2-water.phase);
                if(crest>.88f-.42f*water.strength)
                    a.pen.drawSubpixel(float(x),surface+4+band*4+2*crest,rgb(73,197,215),int(200*water.strength)/band);
            }
            if(y<31 && water.strength>.60f) a.pen.drawPixel(x,y-1,prism::white);
        }
    }
    if(sky==Sky::Rain || sky==Sky::Storm) {
        for(int i=0;i<5;++i) {
            const float age=std::fmod(t*1.37f+i*.37f,1.f);
            const int x=20+i*46+int(water.drift*age*6), y=int(water.surface(x))+4;
            a.line(x-1-age*6,y,x+1+age*6,y,reef::mix(prism::waterTop,prism::ice,int(155*(1-age))));
        }
    }
    constexpr int mast=102,flagLength=14;
    const bool hasWind=c.weather.wind.speed>=0 && c.weather.wind.from>=0;
    if(hasWind) {
        const float tip=mast+water.drift*flagLength;
        a.line(mast,18,mast,6,rgb(112,169,170),1.5f);
        a.line(mast,7,tip,10-3*water.strength+2*std::sin(water.heave),prism::peach,2.6f);
        a.line(mast,7,(mast+tip)*.5f,8,prism::yellowEdge,2.6f);
    }
    if(city) {
        char label[64];snprintf(label,sizeof(label),"%s  %s",city,skyName(sky,c.weather.day));
        const int cap=220-2*margin,width=Art::textWidth(label,cap);
        a.rect(margin+5,5,width+10,21,prism::panel);
        a.text(margin+10,7,label,prism::white,cap);
        if(showOutdoor && sky!=Sky::Unknown && a.pen.top()<26 && a.pen.bottom()>5) {
            char outdoor[16];snprintf(outdoor,sizeof(outdoor),"%.1f°C",c.weather.temperature10/10.);
            int x=margin+10+width+3;
            int w=Art::textWidth(outdoor);
            // Keep the wind vane fixed. A degree sign alone saves the width of the C.
            constexpr int afterFlag=mast+flagLength+5;
            if(hasWind && x<afterFlag && x+w>mast-3) {
                const int compact=w-Art::textWidth("C");
                if(x+compact<=mast-2) w=compact;
                else x=afterFlag;
            }
            a.rect(x-3,5,w+4,21,prism::panel);
            a.text(x,7,outdoor,prism::white,w);
        }
    }
}
inline void toyShape(Art& a,int x,int y,int kind,float t) {
    auto amber=prism::lemon,rose=rgb(255,186,191),cream=prism::white;
    if(kind==0) {a.oval(x,y,9,9,amber);a.oval(x+int(std::sin(t)*3),y,3,8,rose);a.oval(x-3,y-4,3,2,cream);}
    else if(kind==1) {for(int r=5;r<=9;++r)a.pen.drawCircle(x,y,r,r%3?prism::rose:cream);}
    else {a.oval(x,y+2,9,5,amber);a.oval(x+5,y-3,4,4,amber);a.rect(x+8,y-3,4,2,rose);a.pen.drawPixel(x+6,y-4,0);}
}
inline void button(Art& a,HitBox hit,const char* title,Color color) {
    a.rect(hit.x,hit.y,hit.w,hit.h,prism::panel);
    a.centered(hit.x+hit.w/2,hit.y+(hit.h-16)/2,title,color,hit.w-4);
}
inline void menuFooter(Art& a,const ControlMode& mode,int margin,bool last) {
    if(mode.touch) {
        button(a,MenuMore,last?"回到首页":"下一页",prism::mint);
        button(a,MenuBack,"返回",prism::white);
        return;
    }
    const char* hint=mode.oneButton()?"短按选 双击确认 三击返回":
        mode.back?"下键选 确认执行 返回键返回":mode.boot==BootRole::Down?"上下选 下键双击返回":
        mode.chord()?"上下选 单击确认 双击返回":"下键选 单击确认 双击返回";
    a.centered(120,mode.round?194:margin?198:219,hint,prism::ice,166);
}
inline const char* viewName(const PrismView& view) {
    return view.mode==PrismView::Off?"关闭棱镜":view.reflected()?"上下翻转":"原方向";
}
inline void calibrationPanel(Art& a,const UI& ui) {
    const auto& editor=ui.calibration;
    const auto view=editor.draft;
    const int edge=view.margin();
    for(int x:{edge,reef::W-edge-1}) for(int y:{edge,reef::H-edge-1}) {
        a.rect(x==edge?x:x-11,y,12,1,prism::white);
        a.rect(x,y==edge?y:y-11,1,12,prism::white);
    }
    char label[64];
    switch(editor.field) {
    case Calibration::Profile: snprintf(label,sizeof(label),"棱镜   %s mm",editor.profile?"30":"25.4");break;
    case Calibration::Direction: snprintf(label,sizeof(label),"方向   %s",viewName(view));break;
    case Calibration::Size: snprintf(label,sizeof(label),"画幅   %d x %d",view.size(),view.size());break;
    case Calibration::Horizontal: snprintf(label,sizeof(label),"水平   %+d px",view.dx);break;
    case Calibration::Vertical: snprintf(label,sizeof(label),"垂直   %+d px",view.dy);break;
    }
    const bool done=editor.lastField();
    a.rect(34,77,172,80,prism::panel);
    a.centered(120,81,"棱镜校准",prism::mint,164);
    a.centered(120,102,label,prism::lemon,164);
    if(ui.controls.touch) {
        button(a,PrismMinus,"-",prism::white);
        button(a,PrismPlus,"+",prism::white);
        button(a,PrismConfirm,done?"完成":"下一项",prism::mint);
        button(a,PrismBack,"返回",prism::white);
    } else {
        const char* adjust=ui.controls.chord()?"上加 下减":ui.controls.single()?"短按调整":"下键调整";
        const char* confirm=ui.controls.single()?"双击":ui.controls.chord()?"中键":"确认";
        snprintf(label,sizeof(label),"%s   %s%s",adjust,confirm,done?"完成":"下一项");
        a.centered(120,123,label,ui.keyActive?prism::lemon:prism::white,168);
        a.centered(120,140,ui.controls.oneButton()?"三击返回":"双击返回",prism::ice,168);
    }
}
// Saved game time only. The existing simulation owns the clock, including restarts.
inline void formatTankAge(char (&value)[20],uint32_t seconds) {
    if(seconds>=86400) snprintf(value,sizeof(value),"%u天",unsigned(seconds/86400));
    else snprintf(value,sizeof(value),"%02u:%02u:%02u",unsigned(seconds/3600),
                  unsigned(seconds/60%60),unsigned(seconds%60));
}
// Only the resting care label shares its slot. Notices, actions and alerts take priority.
inline bool showTankAge(const Tank& tank,const UI& ui,std::string_view status) {
    return !ui.notice && (tank.state.seconds/4)%2 &&
           (status=="自动照料" || status=="手动照料");
}
// Use the same baseline and edge inset for the two readings. Keep the
// middle of the waterline clear for the lamp, even at a 200 px aperture.
inline const char* prismStatus(const Tank& tank,const Climate& c,const UI& ui,int dance) {
    return ui.notice?ui.notice:tankStatus(tank,c,dance);
}
inline void prismReadings(Art& sky,int margin,const char* temperature,const char* status,Color ink) {
    constexpr int cap=84;
    const int left=margin+8,right=reef::W-left;
    const int w=Art::textWidth(temperature,cap),sw=Art::textWidth(status,cap);
    sky.rect(left-3,35,w+6,19,prism::panel);
    sky.rect(right-sw-3,35,sw+6,19,prism::panel);
    sky.text(left,37,temperature,prism::white,cap);
    sky.text(right-sw,37,status,ink,cap);
}
inline void drawPanel(Art&,const Tank&,const Climate&,const NetworkView&,const UI&);
inline void frame(uint16_t* pixels,const Tank& tank,const Climate& c,const NetworkView& net,const UI& ui,int dance,
                  int top=0,int rows=reef::H,const FrameCache* cache=nullptr) {
    const auto view=ui.view();
    const int margin=view.margin();
    const bool prismTank=ui.page==Page::Tank && view.mode!=PrismView::Off;
    // Only touch controls need a footer inside a prism. Move the native
    // seabed (last row 208) flush with the aperture without scaling the art.
    const bool fullHeight=ui.fullHeight();
    const int lift=bedLift(ui.controls,margin,fullHeight);
    // Render directly into the visible part of this LCD strip. A negative
    // stride reverses scanlines without a second frame or a bitmap resample.
    Art a(pixels,top,rows);
    if(view.mode!=PrismView::Off) {
        if(margin && !cache) std::fill_n(pixels,rows*reef::W,0);
        if(view.reflected())
            a.pen.bind(pixels+(rows-1)*reef::W,-reef::W,reef::H-top-rows,rows);
        a.pen.translate(view.dx,view.dy);
        a.pen.inset(margin);
        if(a.pen.top()>=a.pen.bottom()) return;
    }
    const bool neon=tank.eco.neon();
    a.neon=neon;
    if(ui.coversTank()) return drawPanel(a,tank,c,net,ui);
    if(cache) cache->restore(a.pen,top,rows);
    auto sky=a.translated(0,margin);
    auto bottom=a.translated(0,-lift);
    // Project positions only. Sprites, glyphs and outlines keep their native pixels.
    const float horizontalScale=margin?(92-margin)/96.f:1.f;
    const auto sceneX=[&](float x){return 120+(x-120)*horizontalScale;};
    const auto sceneY=[&](float y){return (margin || lift)?34+margin+(y-34)*(167-margin-lift)/167.f:y;};
    float t=tank.elapsed;char s[96];
    auto paper=prism::white,sea=prism::mint,gold=prism::lemon;
    const auto [tint,deep,shade,opacity]=background(tank);
    if(neon) {
        if(!cache) a.pen.fillRect(0,0,240,240,0);
        luminous::bed(bottom,t,margin,cache!=nullptr);
    } else {
        if(!cache) {
            for(int y=a.pen.top();y<std::min(116-lift,a.pen.bottom());++y)
                a.rect(0,y,240,1,reef::mix(tint,deep,std::clamp((y-32-margin)*255/(84-lift-margin),0,255)));
            seabed(bottom,shade,opacity);
        }
        if(tank.lit(c) && !tank.lamp) {
            // Rim light from the water surface fades with depth. The sensor can
            // light the water during a rainy forecast without changing the sky.
            int centres[3];
            for(int beam=0;beam<3;++beam)
                centres[beam]=134+int(tank.beamBias*.85f)+beam*16+int(std::sin(t*.55f+beam)*(3+6*tank.water.strength));
            for(int y=std::max(32,sky.pen.top());y<std::min(124,sky.pen.bottom());++y) {
                int depth=y-32;
                for(int beam=0;beam<3;++beam) {
                    int center=centres[beam]-depth/3;
                    const int radius=3+depth/16;
                    for(int dx=-radius;dx<=radius;++dx)
                        sky.pen.drawPixel(center+dx,y,rgb(155,224,193),(92-depth)*(radius+1-std::abs(dx))/(radius+1)/3);
                }
            }
        }
        if(tank.lightLevel<.75f || tank.eco.theme) {
            for(int k=0;k<19;++k) {
                int x=margin+8+(k*37)%(224-2*margin),y=margin+60+(k*29)%95;
                a.pen.drawPixel(x,y,prism::ice,int(85+68*std::sin(t+k)));
            }
        }
        // A low-contrast far pane and lines of reflected light on the gravel.
        if(!prismTank) {
            const auto rim=reef::mix(deep,rgb(115,206,218),38);
            a.line(3,64,3,203,rim,.65f);
            a.line(236,64,236,203,rim,.65f);
        }
        for(int i=0;i<9;++i) {
            const float f=t*.48f+i*1.9f+tank.water.heave;
            const int x=margin+8+(i*37)%(224-2*margin)+int(std::sin(f)*4);
            const int y=197+((i*13)%9);
            const auto color=reef::mix(rgb(43,78,89),rgb(154,176,151),int(30+tank.lightLevel*54));
            bottom.line(x-3,y+1,x+2,y,color,.64f);
            bottom.line(x+2,y,x+8,y+1,color,.55f);
        }
    }
    const auto drawSwimmer=[&](unsigned i) {
        if(i>=tank.motion.size()) {
            const auto k=i-tank.motion.size();
            const auto& m=tank.school[k];
            // The seabed and open water have different prism transforms.
            // Blend to the rock's local coordinates at the entrance.
            const auto rock=tank.eco.places[3];
            const float weight=tank.caveDepth(m.x,m.y);
            const float x=sceneX(m.x),y=sceneY(m.y);
            minnow(a,x+weight*(placeX(rock,margin,ui.controls.round)+m.x-rock.x-x),
                   y+weight*(m.y-lift-y),m,tank.lagoon.shoal.age[k],k);
            return;
        }
        const auto& fish=tank.state.stock[i];
        if(fish.life==Life::Fish) {
            Swimmer pos=tank.motion[i];
            const auto& r=tank.care.fish[i];
            const auto& gene=tank.eco.genes[i];
            const Sketch* sketch=r.design && tank.album.drawings[r.design-1].size?&tank.album.drawings[r.design-1]:nullptr;
            const auto outline=fishOutline(fish,gene,pos,sketch,neon);
            // Display magnification cannot change pursuit, contact probability or growth.
            const auto displayLip=[&]() {
                auto tip=tank.lipAt(i,pos);
                return Snout{tip.dx*a.animalScale(),tip.dy*a.animalScale()};
            };
            const float worldX=pos.visualX(),floor=201.f-lift;
            pos.y=std::min(sceneY(pos.visualY()),floor-outline.maxY-1);
            float left=a.pen.left()+1.f,right=a.pen.right()-2.f;
            if(ui.controls.round) {
                const float y=std::max(std::abs(pos.y+outline.minY-119.5f),std::abs(pos.y+outline.maxY-119.5f));
                const float arc=std::sqrt(std::max(0.f,119.f*119.f-y*y));
                left=std::max(left,119.5f-arc);
                right=std::min(right,119.5f+arc);
            }
            pos.x=positionNearWall(worldX,sceneX(worldX),horizontalScale,left-outline.minX,right-outline.maxX);
            const float surface=tank.water.surface(int(pos.x))+margin;
            pos.y=std::max(pos.y,surface-outline.minY+1);
            // Surface food used to disappear behind the readings while the
            // fish was still taking it. Ease out of the clear band on release.
            pos.afterBite=tank.bitePhase(i);
            if(tank.activity[i]==Activity::Eat || pos.afterBite>0) {
                const auto tip=displayLip();
                const float clear=margin+(ui.controls.round?68.f:56.f);
                const float follow=tank.activity[i]==Activity::Eat?1.f:Ventilation::ease(pos.afterBite/.30f);
                pos.y+=std::max(0.f,clear-pos.y-tip.dy)*follow;
            }
            const auto& hunt=tank.hunts[i];
            const float intake=hunt.intake;
            if(intake>0) {
                const auto& p=tank.school[hunt.prey];
                drawIntake(a,pos,displayLip(),tank,i,sceneX(p.x),sceneY(p.y));
            }
            if(sketch) drawingFish(a,pos,*sketch,fish.growth);
            else {
                animal(a,pos,fish,gene,t,intake);
                // Expose the passing tail inside the opening, never through
                // the cheek. Keep the strip and prism clips on the local copy.
                if(intake>.18f && intake<.6f) {
                    const auto& p=tank.school[hunt.prey];
                    const auto tip=displayLip();
                    const auto drop=.62f*mouthProfiles[gene.shape].gape*Snout::width(fish.growth,gene.shape)*a.animalScale()*pos.projection()/54.f;
                    const int x=std::lround(pos.x+tip.dx),y=std::lround(pos.y+tip.dy+drop);
                    auto mouth=a;
                    mouth.pen.clipRect(x-(pos.direction<0),y-1,x+1+(pos.direction>0),y+2);
                    drawIntake(mouth,pos,tip,tank,i,sceneX(p.x),sceneY(p.y));
                }
            }
            // The aperture can move fish away from a wall or the waterline.
            // Complete suction in the same projected coordinates as the lips.
            if(tank.activity[i]==Activity::Eat) for(const auto& p:tank.food) if(p.active && p.eater==int(i)) {
                const auto tip=displayLip();
                const float x=sceneX(p.x),y=sceneY(p.y),k=p.blend();
                const int radius=k<.6f?2:1;
                a.oval(std::lround(x+(pos.x+tip.dx-x)*k),std::lround(y+(pos.y+tip.dy-y)*k),radius,radius,gold);
            }
            if(r.stress>40 || fish.health<60) a.oval(int(pos.x),int(pos.y)-14,2,2,prism::yellowEdge);
        }
        else if(fish.life==Life::Egg) {int x=55+i*12;bottom.oval(x,197,4,neon?6:5,neon?luminous::violet:prism::lemon);
            bottom.oval(x+1,197,1,2,neon?luminous::mint:rgb(174,127,62));}
    };
    struct Entry {float z;unsigned slot;};
    std::array<Entry,std::tuple_size<decltype(tank.motion)>::value+
                     std::tuple_size<decltype(tank.school)>::value> order;
    int count=0;
    const auto enqueue=[&](unsigned slot,float z) {
        int k=count++;
        while(k && order[k-1].z<z) {order[k]=order[k-1];--k;}
        order[k]={z,slot};
    };
    for(unsigned i=0;i<tank.state.stock.size();++i) {
        if(tank.state.stock[i].life==Life::Empty) continue;
        float z=tank.motion[i].z;
        // Keep the whole suction pair together in front of overhanging
        // leaves until the prey or pellet has crossed the mouth.
        if(tank.hunts[i].intake>0) z=-1;
        for(const auto& p:tank.food) if(p.active && p.eater==int(i)) z=-1;
        if(tank.state.stock[i].life==Life::Egg) z=0;
        enqueue(i,z);
    }
    const auto& shoal=tank.lagoon.shoal;
    if(shoal.enabled) for(int i=0;i<int(tank.school.size());++i) {
        const auto& m=tank.school[i];
        if(shoal.age[i]>10 && m.x && !tank.claimed(i,true))
            enqueue(tank.motion.size()+i,m.z);
    }
    int cursor=0;
    const auto swimmersTo=[&](float plane) {
        while(cursor<count && order[cursor].z>=plane) drawSwimmer(order[cursor++].slot);
    };
    landscape(bottom,tank,margin,lift,ReefLayer::Back,ui.controls.round);
    swimmersTo(.66f);
    landscape(bottom,tank,margin,lift,ReefLayer::Rocks,ui.controls.round);
    if(tank.lagoon.shoal.enabled) {
        const auto& group=tank.lagoon.shoal;
        for(int k=0;k<group.plankton;++k) {
            float x=42+(k*53)%151+3*std::sin(t+k);
            a.pen.drawSubpixel(sceneX(x),sceneY(84+(k*29)%81+4*std::sin(t*.7f+k)),sea,150);
        }
        if(tank.crumbs.active) a.oval(120,int(sceneY(tank.crumbs.y)),2,2,gold);
        for(int k=0;k<12;++k) if(group.age[k] && group.age[k]<=10) {
            const int egg=int(std::count_if(group.age.begin(),group.age.begin()+k,[](auto age){return age && age<=10;}));
            const auto& rock=tank.eco.places[3];
            const int x=placeX(rock,margin,ui.controls.round)-2*(std::min(4,group.eggs())-1)+4*(egg%4);
            const int y=std::min(194,int(rock.y)-5)-4*(egg/4);
            if(neon) bottom.pen.drawCircle(x,y,2,luminous::cyan);
            else bottom.oval(x,y,2,2,gold);
            bottom.oval(x,y,1,1,group.age[k]>=7?(neon?luminous::violet:prism::panel):paper);
        }
    }
    bubbles(bottom,t,tank.water,margin,fullHeight?155-lift-margin:155);
    for(const auto& p:tank.droppings) if(p.active) a.oval(int(sceneX(p.x)),int(sceneY(p.y)),2,1,rgb(248,196,137));
    for(const auto& p:tank.food) if(p.active && p.eater<0) a.oval(int(sceneX(p.x)),int(sceneY(p.y)),2,2,gold);
    if(tank.toyEnabled()) toyShape(a,int(sceneX(tank.toyX)),int(sceneY(tank.toyY)),tank.state.toy,t);
    floatingWords(a,tank,margin,lift);
    swimmersTo(.32f);
    landscape(bottom,tank,margin,lift,ReefLayer::Front,ui.controls.round);
    swimmersTo(-1);
    if(dance>=0) {
        auto stage=bottom;stage.wire=neon;
        if(neon) stage.pen.shadeStage(98,204);
        dancers(stage,dance,bottomLift(margin),neon);
    }
    const auto& controls=ui.controls;
    const char* city=cityName(tank.state.city,net);
    atmosphere(sky,c,controls.round?nullptr:city,tank,margin,ui.page==Page::Tank);
    if(tank.startled>0) {
        const float age=1.1f-tank.startled;
        for(int ring=0;ring<2;++ring) {
            const float radius=age*42-ring*8;
            if(radius<1) continue;
            for(int j=0;j<42;++j) {
                const float angle=j*.1496f;
                a.pen.drawPixel(int(sceneX(tank.knockAt))+int(radius*std::cos(angle)),int(sceneY(tank.knockY))+int(radius*.48f*std::sin(angle)),
                                prism::ice,int(225*tank.startled/1.1f));
            }
        }
    }
    careScene(a,tank,margin,lift,controls.round);
    if(!fullHeight) bottom.rect(0,209,240,31+lift,prism::panel);
    if(neon) {
        sea=luminous::cyan;gold=luminous::pink;paper=luminous::ice;
        if(!fullHeight) bottom.line(margin+8,209,231-margin,209,luminous::blue);
    }
    if(ui.page==Page::Prism) {calibrationPanel(a,ui);return;}
    if(ui.page==Page::Tank) {
        snprintf(s,sizeof(s),"缸温 %.1f°C",tank.care.water10/10.);
        char age[20];
        formatTankAge(age,tank.state.seconds);
        if(prismTank) {
            const char* status=prismStatus(tank,c,ui,dance);
            const bool showAge=showTankAge(tank,ui,status);
            prismReadings(sky,margin,s,showAge?age:status,showAge?paper:gold);
            if(fullHeight) return;
        } else if(controls.round) {
            char label[70];
            if(c.weather.sky==Sky::Unknown) snprintf(label,sizeof(label),"%s 天气待更新",city);
            else snprintf(label,sizeof(label),"%s %s %.1f°C",city,skyName(c.weather.sky,c.weather.day),c.weather.temperature10/10.);
            button(a,{50,26,140,19},label,paper);
            button(a,{39,47,91,19},s,paper);
            if(dance>=0) button(a,{133,47,68,19},performanceName(tank),gold);
            else button(a,{133,47,68,19},age,paper);
        } else {
            sky.rect(margin+5,35,91,19,prism::panel);sky.text(margin+8,37,s,paper);
            if(dance>=0) {sky.rect(174-margin,35,61,19,prism::panel);sky.text(177-margin,37,performanceName(tank),gold);}
            else {
                const int x=reef::W-margin-8-Art::textWidth(age);
                sky.rect(x-3,35,reef::W-margin-5-x,19,prism::panel);
                sky.text(x,37,age,paper);
            }
        }

        const char* warning=nullptr;
        if(tank.job.action!=Action::Idle) warning=actionName(tank.job.action);
        else if(tank.count(Life::Fish)==0 && tank.count(Life::Egg)==0) warning="投喂可放入两尾新鱼";
        else if(tank.care.water10<150) warning="环境偏冷 · 小鱼正在失去体力";
        else if(tank.care.water10>330) warning="环境偏热 · 小鱼正在失去体力";
        else if(tank.state.waste>=65) warning="鱼缸需要清理";
        else if(!tank.lit(c) && tank.day(c)) warning="光照不足 · 暂停生长";
        const char* feedback=ui.notice?ui.notice:warning && (tank.job.action!=Action::Idle || tank.state.seconds%9<4)?warning:nullptr;
        if(controls.touch) {
            if(!prismTank && feedback) button(a,{26,69,188,20},feedback,gold);
            const auto box=[&](TankButton id){return tankButton(id,margin,controls.round);};
            button(a,box(EnvironmentButton),"环境",sea);button(a,box(CareButton),"照料",sea);
            button(a,box(FeedButton),"投喂",paper);button(a,box(ToyButton),"玩具",gold);
        } else if(controls.round) {
            if(feedback) button(a,{37,69,166,20},feedback,gold);
            button(a,{63,202,114,20},"短按喂 双击照料",paper);
        } else if(feedback) a.text(8,217,feedback,gold,224);
        else if(controls.menuChord()) {
            a.text(9,217,"上 环境",sea);a.text(88,217,"中 喂食",paper);a.text(163,217,"下 玩具",gold);
        } else a.centered(120,217,controls.back?"确认投喂   返回键照料":"短按投喂   双击照料",paper,220);
        return;
    }
    drawPanel(a,tank,c,net,ui);
}

inline void drawPanel(Art& a,const Tank& tank,const Climate& c,const NetworkView& net,const UI& ui) {
    const auto view=ui.view();
    const int margin=view.margin();
    const auto& controls=ui.controls;
    const bool compact=controls.round||controls.touch;
    const char* city=cityName(tank.state.city,net);
    const bool neon=a.neon;
    const auto paper=neon?luminous::ice:prism::white,sea=neon?luminous::cyan:prism::mint;
    const auto mute=neon?luminous::violet:prism::ice,gold=neon?luminous::pink:prism::lemon;
    char s[96];
    if(margin) a.rect(margin,margin,view.size(),view.size(),prism::panel);
    else if(compact) a.rect(35,40,170,170,prism::panel);
    else {a.rect(8,37,224,196,prism::panel);a.rect(8,37,224,2,sea);}
    if(neon) {
        const int x=compact?40:margin?margin+6:12,y=compact?40:margin?margin+2:37;
        for(int i:{-1,1}) {
            int u=i<0?x:239-x;
            a.line(u,y,u-12*i,y,luminous::cyan);
            a.line(u,y,u,y+9,luminous::cyan);
        }
    }
    if(ui.page==Page::Habitat) {
        const char* feeds[]={"口粮 · 通用粮","口粮 · 藻类粮","口粮 · 蛋白粮"};
        const char* seeds[]={"丝草","圆叶草","剑草","矮珍珠","莫斯","水榕","红宫廷","金鱼藻","浮萍","睡莲","迷你椒草","鹿角苔"};
        const char* zones[]={"清理 · 左侧","清理 · 中间","清理 · 右侧"};
        const auto& pool=tank.lagoon.shoal.nursery;
        char clutch[48]="投放鱼卵 · 4 枚";
        if(pool.wait) snprintf(clutch,sizeof(clutch),"投卵 · 还需%d分",pool.wait);
        char plant[40],fish[44],picture[40];
        snprintf(plant,sizeof(plant),"种苗 · %s",seeds[ui.seed]);
        int id=ui.seat<0?0:ui.seat<8?tank.eco.genes[ui.seat].id:tank.refuge[ui.seat-8].gene.id;
        snprintf(fish,sizeof(fish),"选鱼 · %s %d",ui.seat<8?"主缸":"休养",id);
        snprintf(picture,sizeof(picture),"选画 · %d",ui.picture+1);
        const char* names[]={"暂养小鱼群","和平共处","追逐嬉戏",ui.confirmHunt?"确认捕食 · 可吃光":"自然捕食 · 需确认",
            tank.lagoon.farewellMusic()?"捕食送别 · 开":"捕食送别 · 关",
            "喂小鱼群","补回亲鱼",clutch,"擦拭缸壁","捞出落叶","修剪最密水草","补种丝草",
            "增氧","加热","降温","循环过滤","清洗滤棉","局部换水","补充水位",feeds[tank.lagoon.diet],plant,"分区补种",
            zones[ui.zone],"分区擦壁","分区吸底","分区捞叶","分区修剪",ui.seat<0?"选择一尾鱼":fish,
            ui.seat<8?"送去休养":"接回主缸",ui.picture<0?"选择画作":picture,
            ui.picture>=0 && tank.album.drawings[ui.picture].size &&
              std::any_of(tank.care.fish.begin(),tank.care.fish.end(),[&](auto r){return r.design==ui.picture+1;})?"收回画作":"换入画作",
            tank.journal.replant?"空缸补种 · 开":"空缸补种 · 关","放入蝠鲼","放入水母","返回"};
        static_assert(std::size(names)==habitatCount);
        if(ui.seat>=0 && ui.selectedRoster!=tank.roster) std::snprintf(fish,sizeof(fish),"请重新选鱼");
        if(ui.picture>=0 && ui.selectedRoster!=tank.roster) std::snprintf(picture,sizeof(picture),"请重新选择");
        char exchange[40];
        if(ui.confirmRow>=0 && ui.confirmRow==ui.row && ui.row<habitatCount) {
            snprintf(exchange,sizeof(exchange),"%s %u",ui.pickingPicture?"确认换出":"确认休养",unsigned(ui.outgoingId));
            names[ui.row]=ui.selectedRoster==tank.roster?exchange:"请重新选择";
        }
        const int size=pageRows(controls),first=ui.row/size*size;
        const auto& group=tank.lagoon.shoal;
        const char* status[]={"暂养","调水","补群","缺食","孵化中","结伴","已吃饱","觅食","追逐","待成鱼","回洞"};
        snprintf(s,sizeof(s),"小鱼 %d · %s  %d/%d",group.fish(),status[tank.groupStatus()],first/size+1,(habitatCount+size-1)/size);
        if(group.enabled && group.eggs() && tank.safeWater())
            snprintf(s,sizeof(s),"小鱼%d %s%d %d分 %d/%d",group.fish(),group.nursery.supplied?"洞卵":"缸卵",
                     group.eggs(),group.hatchMinutes(),first/size+1,(habitatCount+size-1)/size);
        else if(group.enabled && group.mode==2 && group.occupied()<=Shoal::clutchSize && group.nursery.wait && tank.safeWater())
            snprintf(s,sizeof(s),"小鱼%d 等卵%d分 %d/%d",group.fish(),group.nursery.wait,first/size+1,(habitatCount+size-1)/size);
        a.centered(120,compact?42:margin?25:40,s,sea,160);
        for(int j=first;j<std::min(habitatCount,first+size);++j) {
            auto box=menuItem(j-first,controls,margin);
            if(j==ui.row) a.rect(box.x,box.y,box.w,box.h,ui.keyActive?rgb(25,91,104):prism::selected);
            const int y=box.y+(box.h-16)/2;
            a.text(box.x+6,y,names[j],paper,box.w-16);
            if(j==(group.enabled?group.mode+1:0)) a.oval(box.x+box.w-7,y+8,3,3,sea);
        }
        menuFooter(a,controls,margin,first+size>=habitatCount);
    } else if(ui.page==Page::Menu) {
        const int size=pageRows(controls);
        snprintf(s,sizeof(s),"照料菜单  %d/%d",ui.row/size+1,(menuCount(controls)+size-1)/size);
        if(compact) a.centered(120,43,s,sea,150);
        else if(margin) a.centered(120,25,s,sea,150);
        else a.text(18,40,s,sea);
        const char* rows[]={"吸底清污","天气地点","模拟灯","环境与鱼群","手机配网","鱼缸声音","换玩具","棱镜校准","自动照料","局域网互动","回到鱼缸","生态养护","玩具开关","外部音乐起舞","鱼缸皮肤"};
        static_assert(std::size(rows)==std::size(careOrder));
        const int count=pageRows(controls),first=ui.row/count*count;
        const int end=std::min(menuCount(controls),first+count);
        for(int j=first;j<end;++j) {
            const auto hit=menuItem(j-first,controls,margin);
            const int y=hit.y+(hit.h-16)/2;
            if(j==ui.row) a.rect(hit.x,hit.y,hit.w,hit.h,ui.keyActive?rgb(25,91,104):prism::selected);
            const int action=menuAction(j,controls);
            a.text(hit.x+7,y,rows[action],action==6 && !tank.toyEnabled()?mute:paper);
            const int value=compact?127:margin?125:139,cap=compact?68:margin?100-margin:85;
            if(action==skinAction) a.text(value,y,tank.eco.neon()?"赛博":"经典",gold,cap);
            if(action==autoDanceAction) a.text(value,y,tank.autoDanceEnabled()?"开启":"关闭",gold,cap);
            if(action==toySwitchAction) a.text(value,y,tank.toyEnabled()?"开启":"关闭",gold,cap);
            if(action==6) {
                constexpr const char* toys[]={"彩球","游泳圈","小黄鸭"};
                a.text(value,y,toys[tank.state.toy],tank.toyEnabled()?gold:mute,cap);
            }
            if(action==8) a.text(value,y,tank.care.automatic?"开启":"关闭",gold,cap);
            if(action==7) a.text(value,y,view.mode?viewName(view):"关闭",gold,cap);
            if(action==1) a.text(value,y,city,gold,cap);
            if(action==5) {
                snprintf(s,sizeof(s),"%d / %d",ui.volume,maxVolume);
                a.text(value,y,ui.soundOn && ui.volume ? s : "静音",gold,cap);
            }
            if(action==2) a.text(value,y,c.sensors.lux>=0 || c.sensors.cameraLevel>=0?"实测优先":lampName(tank.state.lamp),gold,cap);
        }
        menuFooter(a,controls,margin,end==menuCount(controls));
    } else if(ui.page==Page::Play) {
        a.rect(35,32,170,181,prism::panel);
        a.centered(120,34,"同一网络扫码互动",sea,154);
        if(net.play.address[0] && net.play.qr[0]==25) {
            a.rect(71,52,99,99,0xffff);
            for(int row=0;row<25;++row) {
                const int y=64+row*3;
                if(y+3<=a.pen.top() || y>=a.pen.bottom()) continue;
                for(int col=0;col<25;++col) if(net.play.module(col,row))
                    a.rect(83+col*3,y,3,3,0);
            }
            a.centered(120,152,net.play.address,paper,168);
            snprintf(s,sizeof(s),"互动码  %s",net.play.pin);a.centered(120,171,s,gold,164);
        } else a.centered(120,110,net.setup?"请先关闭配网热点":"等待无线局域网连接",paper,164);
        if(controls.touch) button(a,ReturnButton,"返回",gold);
        else a.centered(120,193,"确认返回",sea,142);
    } else if(ui.page==Page::Climate) {
        const int left=compact || margin?42:18;
        const int cap=compact || margin?155:200;
        a.text(left,45,"环境与鱼群",sea,cap);
        snprintf(s,sizeof(s),"鱼 %d   卵 %d   污物 %d/100",tank.count(Life::Fish),tank.count(Life::Egg),tank.state.waste);
        a.text(left,64,s,paper,cap);
        if(c.sensors.temperature10!=-10000) snprintf(s,sizeof(s),"室外探头  %.1f°C",c.sensors.temperature10/10.);else snprintf(s,sizeof(s),"室外探头  未连接");
        a.text(left,82,s,paper,cap);
        if(c.weather.sky!=Sky::Unknown) snprintf(s,sizeof(s),"预报气温  %.1f°C",c.weather.temperature10/10.);else snprintf(s,sizeof(s),"预报气温  待更新");
        a.text(left,100,s,paper,cap);
        if(c.weather.wind.speed>=0) {
            snprintf(s,sizeof(s),"风 %.1f m/s",c.weather.wind.speed);
            if(c.weather.wind.gust>=0) snprintf(s,sizeof(s),"风 %.1f  阵风 %.1f m/s",c.weather.wind.speed,c.weather.wind.gust);
        } else snprintf(s,sizeof(s),"预报风速  待更新");
        a.text(left,118,s,paper,cap);
        if(c.sensors.lux>=0) snprintf(s,sizeof(s),"实测光照  %d lx",c.sensors.lux);
        else if(c.sensors.cameraLevel>=0) snprintf(s,sizeof(s),"镜头亮度  %d/100",c.sensors.cameraLevel);
        else snprintf(s,sizeof(s),"模拟光照  %s",c.lit()?"明亮":"暗");
        a.text(left,137,s,paper,cap);
        a.text(left,155,net.online?"已联网 · Open-Meteo":"离线养鱼",mute,cap);
        a.text(left,173,!ui.micReady?"麦克风 · 未就绪":tank.autoDanceEnabled()?"麦克风 · 正在听音乐":"外部音乐起舞 · 关闭",mute,cap);
        if(controls.touch) button(a,ReturnButton,"返回",gold);
        else a.centered(120,197,"确认返回",gold,166);
    } else {
        const int left=compact || margin?43:18;
        constexpr int modules=SetupQr::modules,pitch=3,quiet=4,side=(modules+2*quiet)*pitch;
        constexpr int x=(reef::W-side)/2,y=143-side;
        const bool showQr=net.setup && net.setupQr.data[0]==modules && view.size()>=170 &&
                          margin<=y && reef::H-margin>=ReturnButton.y+ReturnButton.h;
        if(!showQr) a.text(left,45,"手机配网与天气地点",sea);
        if(showQr) {
            a.rect(35,y,170,181,prism::panel);
            a.rect(x,y,side,side,0xffff);
            for(int row=0;row<modules;++row) {
                const int py=y+(quiet+row)*pitch;
                if(py+pitch<=a.pen.top() || py>=a.pen.bottom()) continue;
                for(int col=0;col<modules;++col) if(qrcodegen_getModule(net.setupQr.data,col,row))
                    a.rect(x+(quiet+col)*pitch,py,pitch,pitch,0);
            }
            snprintf(s,sizeof(s),"扫码连接 %s",setupSsid);a.centered(120,144,s,sea,166);
            snprintf(s,sizeof(s),"密码  %s",net.password);a.centered(120,160,s,paper,166);
            a.centered(120,176,net.saved?"192.168.4.1  已保存":"配网页 192.168.4.1",net.saved?gold:paper,166);
        } else if(net.setup) {
            a.centered(120,76,"连接热点 ReefBand",paper,166);
            snprintf(s,sizeof(s),"密码  %s",net.password);a.centered(120,103,s,paper,166);
            a.centered(120,130,"192.168.4.1",paper,166);
            if(net.saved) a.centered(120,155,"已保存",gold,166);
        } else if(controls.touch) button(a,SetupButton,"开启热点",paper);
        else a.centered(120,83,"确认键开启热点",paper,166);
        if(controls.touch) button(a,ReturnButton,"返回",mute);
        else a.centered(120,198,controls.back?"返回键关闭热点":"双击返回",mute,166);
    }
}
}
