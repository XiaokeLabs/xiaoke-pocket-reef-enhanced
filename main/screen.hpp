#pragma once
#include "environment.hpp"
#include "performers.hpp"
#include "reef_scene.hpp"
#include <cstdio>
namespace band {
enum class Page { Tank, Menu, Climate, Setup };
struct UI { Page page=Page::Tank; int row=0; const char* notice=nullptr; bool micReady=false,soundOn=true; int volume=defaultVolume; };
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
inline void atmosphere(Art& a,const Climate& c,const char* city,const Tank& tank) {
    const float t=tank.elapsed;
    const Water& water=tank.water;
    auto sky=c.weather.sky;
    auto top=sky==Sky::Clear && c.weather.day?prism::skyTop:prism::skyNight;
    for(int y=0;y<32;++y) a.rect(0,y,240,1,reef::mix(top,prism::horizon,y*4));
    if(sky==Sky::Clear) {
        int x=167,y=13;a.oval(x,y,7,7,c.weather.day?prism::lemon:prism::white);
        if(c.weather.day) a.oval(x,y,4,4,prism::white);
        if(!c.weather.day) a.oval(x-3,y-3,6,6,top);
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
    for(int x=0;x<240;++x) {
        int y=int(std::lround(water.surface(x)));
        if(y>31) a.rect(x,31,1,y-31,reef::mix(top,prism::horizon,124));
        else a.rect(x,y,1,33-y,prism::waterTop);
        a.rect(x,y+1,1,1+int(3*water.strength),reef::mix(rgb(15,70,86),rgb(47,153,167),int(water.strength*200)));
        a.pen.drawPixel(x,y,prism::surface);
        if(water.strength>.23f) {
            for(int band=1;band<=2;++band) {
                float crest=std::sin(x*.115f+band*2-water.phase);
                if(crest>.88f-.42f*water.strength)
                    a.pen.drawPixel(x,y+4+band*4+int(2*crest),rgb(73,197,215),int(200*water.strength)/band);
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
    if(tank.startled>0) {
        const float age=1.1f-tank.startled;
        for(int ring=0;ring<2;++ring) {
            const float radius=age*42-ring*8;
            if(radius<1) continue;
            for(int j=0;j<42;++j) {
                const float angle=j*.1496f;
                a.pen.drawPixel(120+int(radius*std::cos(angle)),45+int(radius*.20f*std::sin(angle)),
                                prism::ice,int(225*tank.startled/1.1f));
            }
        }
    }
    if(c.weather.wind.speed>=0 && c.weather.wind.from>=0) {
        const int mast=102;
        const float tip=mast+water.drift*14;
        a.line(mast,18,mast,6,rgb(112,169,170),1.5f);
        a.line(mast,7,tip,10-3*water.strength+2*std::sin(water.heave),prism::peach,2.6f);
        a.line(mast,7,(mast+tip)*.5f,8,prism::yellowEdge,2.6f);
    }
    char label[64];snprintf(label,sizeof(label),"%s  %s",city,skyName(sky,c.weather.day));
    a.rect(5,5,std::max(sky==Sky::Unknown?103:80,int(std::string_view(city).size()/3)*13+(sky==Sky::Unknown?78:40)),21,prism::panel);a.text(10,7,label,prism::white);
}
inline void toyShape(Art& a,int x,int y,int kind,float t) {
    auto amber=prism::lemon,rose=rgb(255,186,191),cream=prism::white;
    if(kind==0) {a.oval(x,y,9,9,amber);a.oval(x+int(std::sin(t)*3),y,3,8,rose);a.oval(x-3,y-4,3,2,cream);}
    else if(kind==1) {for(int r=5;r<=9;++r)a.pen.drawCircle(x,y,r,r%3?prism::rose:cream);}
    else {a.oval(x,y+2,9,5,amber);a.oval(x+5,y-3,4,4,amber);a.rect(x+8,y-3,4,2,rose);a.pen.drawPixel(x+6,y-4,0);}
}
inline void frame(uint16_t* pixels,const Tank& tank,const Climate& c,const NetworkView& net,const UI& ui,int dance) {
    Art a(pixels);
    float t=tank.elapsed;char s[96];
    auto paper=prism::white,sea=prism::mint,mute=prism::ice,gold=prism::lemon;
    for(int y=0;y<116;++y)
        a.rect(0,y,240,1,reef::mix(prism::waterTop,rgb(2,9,18),std::min(255,y*3)));
    seabed(a);
    if(c.lit()) {
        // Rim light from the water surface fades with depth. The sensor can
        // light the water during a rainy forecast without changing the sky.
        for(int y=32;y<124;++y) {
            int depth=y-32;
            for(int beam=0;beam<3;++beam) {
                int center=134+int(tank.beamBias*.85f)+beam*16-depth/3+int(std::sin(t*.55f+beam)*(3+6*tank.water.strength));
                int radius=2+depth/19;
                for(int dx=-radius;dx<=radius;++dx)
                    a.pen.drawPixel(center+dx,y,rgb(155,224,182),(92-depth)*(radius+1-std::abs(dx))/(radius+1)/2);
            }
        }
    }
    kelp(a,t,tank.water);
    bubbles(a,t,tank.water);
    for(int j=0;j<tank.state.waste/3;++j) a.oval(8+(j*29)%223,202+j%4,2,1,rgb(219,173,123));
    for(const auto& p:tank.droppings) if(p.active) a.oval(int(p.x),int(p.y),2,1,rgb(248,196,137));
    for(const auto& p:tank.food) if(p.active) a.oval(int(p.x),int(p.y),2,2,gold);
    toyShape(a,int(tank.toyX),int(tank.toyY),tank.state.toy,t);
    for(unsigned i=0;i<tank.state.stock.size();++i) {
        const auto& fish=tank.state.stock[i];
        if(fish.life==Life::Fish) animal(a,tank.motion[i],fish,i,t);
        else if(fish.life==Life::Egg) {int x=55+i*12;a.oval(x,197,4,5,prism::lemon);a.oval(x+1,197,1,2,rgb(174,127,62));}
    }
    if(dance>=0) dancers(a,dance);
    atmosphere(a,c,cityName(tank.state.city,net),tank);
    a.rect(0,209,240,31,prism::panel);
    if(ui.page==Page::Tank) {
        if(c.hasTemperature()) snprintf(s,sizeof(s),"%s %+.1f°C",c.sensors.temperature10!=-10000?"探头":"室外",c.temperature()/10.);
        else snprintf(s,sizeof(s),"室外 --");
        a.rect(5,35,91,19,prism::panel);a.text(8,37,s,paper);
        if(dance>=0) {a.rect(174,35,61,19,prism::panel);a.text(177,37,"随乐起舞",gold);}

        const char* warning=nullptr;
        if(tank.count(Life::Fish)==0 && tank.count(Life::Egg)==0) warning="中键放入两尾新鱼";
        else if(c.hasTemperature() && c.temperature()<100) warning="环境偏冷 · 小鱼正在失去体力";
        else if(c.hasTemperature() && c.temperature()>340) warning="环境偏热 · 小鱼正在失去体力";
        else if(tank.state.waste>=65) warning="鱼缸需要清理 · 按住上下键";
        else if(!c.lit()) warning="光照不足 · 暂停生长";
        if(ui.notice) a.text(8,217,ui.notice,gold);
        else if(warning && tank.state.seconds%9<4) a.text(8,217,warning,gold);
        else {
            a.text(9,217,"上 环境",sea);a.text(88,217,"中 喂食",paper);a.text(163,217,"下 玩具",gold);
        }
        return;
    }
    a.rect(8,37,224,196,prism::panel);a.rect(8,37,224,2,sea);
    if(ui.page==Page::Menu) {
        a.text(18,45,"赛博养鱼改进版",sea);
        const char* rows[]={"清理排泄物","天气地点","模拟灯","环境与鱼群","手机配网","鱼缸声音","回到鱼缸"};
        for(int j=0;j<7;++j) {
            int y=66+j*19; if(j==ui.row)a.rect(14,y-1,211,19,prism::selected);
            a.text(22,y,rows[j],paper);
            if(j==1) a.text(139,y,cityName(tank.state.city,net),gold);
            if(j==5) {
                snprintf(s,sizeof(s),"%d / %d",ui.volume,maxVolume);
                a.text(139,y,ui.soundOn && ui.volume ? s : "静音",gold);
            }
            if(j==2) a.text(139,y,c.sensors.lux>=0 || c.sensors.cameraLevel>=0?"实测优先":lampName(tank.state.lamp),gold);
        }
        a.text(18,206,"上下选择   中键执行",mute);
    } else if(ui.page==Page::Climate) {
        a.text(18,45,"环境与鱼群",sea);
        snprintf(s,sizeof(s),"鱼 %d   卵 %d   污物 %d/100",tank.count(Life::Fish),tank.count(Life::Egg),tank.state.waste);
        a.text(18,64,s,paper);
        if(c.sensors.temperature10!=-10000) snprintf(s,sizeof(s),"室外探头  %.1f°C",c.sensors.temperature10/10.);else snprintf(s,sizeof(s),"室外探头  未连接");
        a.text(18,82,s,paper);
        if(c.weather.sky!=Sky::Unknown) snprintf(s,sizeof(s),"预报气温  %.1f°C",c.weather.temperature10/10.);else snprintf(s,sizeof(s),"预报气温  待更新");
        a.text(18,100,s,paper);
        if(c.weather.wind.speed>=0) {
            snprintf(s,sizeof(s),"风 %.1f m/s",c.weather.wind.speed);
            if(c.weather.wind.gust>=0) snprintf(s,sizeof(s),"风 %.1f  阵风 %.1f m/s",c.weather.wind.speed,c.weather.wind.gust);
        } else snprintf(s,sizeof(s),"预报风速  待更新");
        a.text(18,118,s,paper);
        if(c.sensors.lux>=0) snprintf(s,sizeof(s),"实测光照  %d lx",c.sensors.lux);
        else if(c.sensors.cameraLevel>=0) snprintf(s,sizeof(s),"镜头亮度  %d/100",c.sensors.cameraLevel);
        else snprintf(s,sizeof(s),"模拟光照  %s",c.lit()?"明亮":"暗");
        a.text(18,137,s,paper);
        a.text(18,163,net.online?"已联网 · Open-Meteo":"离线养鱼",mute);
        a.text(18,180,ui.micReady?"麦克风 · 正在听音乐":"麦克风 · 未就绪",mute);
        a.text(18,204,"中键返回",gold);
    } else {
        a.text(18,45,"手机配网与天气地点",sea);
        if(net.setup) {
            a.text(18,76,"手机连接热点 ReefBand",paper);
            snprintf(s,sizeof(s),"密码  %s",net.password);a.text(18,103,s,paper);
            a.text(18,130,"浏览器  192.168.4.1",paper);
            if(net.saved)a.text(18,158,"已保存",gold);
        } else a.text(18,83,"中键开启设备热点",paper);
        a.text(18,198,"下键返回",mute);
    }
}
}
