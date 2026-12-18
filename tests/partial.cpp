// SPDX-License-Identifier: MIT
#include "frame_scene.hpp"
#include "frame_delta.hpp"
#include <cstdio>
#include <cassert>
#include <thread>

using namespace band;
using Image=std::array<Color,reef::W*reef::H>;
static Image reference,buffers[2];
static Color bed[FrameCache::bytes/sizeof(Color)];
struct Panel {
    Image displayed{};
    bool presentWindow(const Color* p,int x,int top,int width,int rows) {
        assert(x>=0 && x+width<=reef::W && width>0 && width%2==0);
        assert(top>=0 && top+rows<=reef::H && rows>0);
        for(int y=0;y<rows;++y) std::copy_n(p+y*reef::W+x,width,displayed.data()+(top+y)*reef::W+x);
        return true;
    }
    bool presentRows(const Color* p,int top,int rows) {return presentWindow(p,0,top,reef::W,rows);}
};
// Exercise both buffer histories across real page transitions. The setup
// and play codes cross different worker/strip boundaries and can change
// while the menu stays open.
static void panels() {
    UI ui;Tank tank;Climate climate;NetworkView net;
    FrameCache cache;
    FrameDelta<reef::W,reef::H> delta;
    static Panel panel;
    static Image strips;
    assert(tank.admit(mantaKind) && tank.admit(jellyKind) && tank.fishGroup(1));
    tank.restorePositions();
    std::strcpy(net.play.address,"192.0.2.18:8080");
    std::strcpy(net.password,"1234567890");
    assert(net.setupQr.encode(net.password));
    constexpr Page route[]={Page::Tank,Page::Menu,Page::Play,Page::Play,Page::Play,
        Page::Play,Page::Menu,Page::Setup,Page::Setup,Page::Climate,Page::Habitat,
        Page::Prism,Page::Menu,Page::Tank};
    int frames=0;
    for(int layout=0;layout<32;++layout) {
        ui.controls=controlMode(3);
        ui.controls.round=layout%8==7;
        ui.controls.touch=layout&4;
        const int m=layout&2?12:0;
        ui.prismView={uint8_t(layout%8==0?0:1+(layout&1)),uint8_t(m),int8_t(-m),int8_t(m)};
        ui.calibration.draft=ui.prismView;
        tank.eco.setNeon(layout&8);
        cache.bed=layout<16?nullptr:bed;
        for(unsigned n=0;n<std::size(route);++n,++frames) {
            ui.page=route[n];
            ui.row=ui.page==Page::Habitat?habitatCount-1:0;
            net.setup=n==8;
            if(n==2) net.play.qr[0]=0;
            if(n==3 || n==5) {
                std::strcpy(net.play.pin,n==3?"012345":"987654");
                assert(net.play.encode());
            }
            tank.advance(.05f,climate);
            const int pose=layout&1?frames%512:-1;
            auto& buf=buffers[frames%2];
            FrameScene scene{buf.data(),tank,climate,net,ui,pose,&cache};
            scene.prepare();
            const int y=scene.split();
            std::thread worker([&]{scene.draw(y,reef::H-y);});
            scene.draw(0,y);worker.join();
            delta.compare(buf.data(),!frames || (scene.cache && scene.cache->rebuild)?nullptr:panel.displayed.data());
            if(n==4) {
                assert(delta.pixels<buf.size()/2);
                if(ui.coversTank()) assert(delta.pixels==0);
            }
            if(n==3 || n==5) assert(delta.pixels>0);
            assert(delta.send(panel,buf.data()));
            reference.fill(0);
            frame(reference.data(),tank,climate,net,ui,pose);
            assert(buf==reference && panel.displayed==reference);
            for(int top=0;top<reef::H;top+=17)
                frame(strips.data()+top*reef::W,tank,climate,net,ui,pose,top,std::min(17,reef::H-top));
            assert(strips==reference);
        }
    }
    std::printf("PASS %d panel transitions, QR rotation, strips, split and LCD parity\n",frames);
}

int main() {
    static Panel panel;
    FrameDelta<reef::W,reef::H> delta;
    delta.compare(reference.data(),nullptr);
    assert(delta.pixels==reference.size());
    delta.compare(reference.data(),panel.displayed.data());
    assert(delta.pixels==0);
    reference.front()=reference[reef::W-1]=reference.back()=1;
    delta.compare(reference.data(),panel.displayed.data());
    assert(delta.pixels==3*8*16 && delta.send(panel,reference.data()) && panel.displayed==reference);
    unsigned long long sent=0;
    FrameCache cache;
    UI ui;Tank t;Climate c;NetworkView net;
    assert(t.admit(mantaKind) && t.admit(jellyKind) && t.fishGroup(1));
    for(auto& f:t.state.stock) f.growth=88;
    t.restorePositions();
    for(auto& a:t.lagoon.shoal.age) a=Shoal::adult;
    for(int i=0;i<2048;++i) {
        const int n=i/32,m=n%3==0?0:n%3==1?12:20;
        ui.prismView={uint8_t(n%5==0?0:1+(n/3)%2),uint8_t(m),int8_t(n&1?m:-m),int8_t(n&2?m:-m)};
        ui.controls=controlMode(3);ui.controls.touch=n%4==1;ui.controls.round=n%7==0;
        ui.page=i%137==21?Page::Menu:Page::Tank;
        cache.bed=i<4?nullptr:bed;
        if(i%107==0)t.splash(160,123);
        if(i%85==0)t.feed();
        t.advance(.05f,c);
        t.eco.theme=(i/73)%4;t.eco.setNeon((i/19)%2);
        t.lightLevel=(i%89<70)?1.f:(i%89)/90.f;
        c.weather.sky=i%23<10?Sky::Rain:Sky::Clear;
        const int pose=i%53<25?i&511:-1;
        auto& buf=buffers[i%9==0?0:i%2];
        FrameScene scene{buf.data(),t,c,net,ui,pose,&cache};
        scene.prepare();
        if(i%5) {
            const int y=scene.split();
            std::thread worker([&]{scene.draw(y,reef::H-y);});
            scene.draw(0,y);worker.join();
        } else scene.draw(0,reef::H);
        delta.compare(buf.data(),i==0?nullptr:panel.displayed.data());
        sent+=delta.pixels;
        assert(delta.send(panel,buf.data()));
        assert(panel.displayed==buf);
        reference.fill(0);
        frame(reference.data(),t,c,net,ui,pose);
        if(reference!=buf) {
            const auto k=std::mismatch(reference.begin(),reference.end(),buf.begin()).first-reference.begin();
            std::fprintf(stderr,"frame=%d pos=%ld,%ld expected=%04x actual=%04x\n",i,long(k%240),long(k/240),reference[k],buf[k]);
            return 1;
        }
    }
    assert(sent<2048*reference.size());
    panels();
    std::printf("PASS differential transfer %llu / %zu pixels\n",sent,2048*reference.size());
    std::puts("PASS 2048 retained frames vs clean redraw, 117964800 pixels including swaps, menu, optics and light changes");
}
