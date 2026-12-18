// SPDX-License-Identifier: MIT
#pragma once
#include "reef_scene.hpp"
#include "live.hpp"
#include <array>
#include <cstring>

namespace band {
struct Background {
    Color tint,deep,shade;
    unsigned opacity;
};
inline Background background(const Tank& tank) {
    constexpr Color surfaceTones[]={prism::waterTop,rgb(63,24,22),rgb(4,49,72),rgb(44,19,76)};
    constexpr Color floorTones[]={rgb(2,9,18),rgb(70,16,44),rgb(7,61,91),rgb(46,16,95)};
    const auto theme=tank.eco.palette();
    Color tint=reef::mix(rgb(3,6,22),surfaceTones[theme],int(tank.lightLevel*255));
    const int dim=int(75*(1-tank.lightLevel));
    Color shade=reef::mix(floorTones[theme],rgb(2,7,25),dim*3);
    const unsigned opacity=(theme?68:0)+dim;
    const Color deep=reef::mix(rgb(2,9,18),shade,opacity);
    return {tint,deep,shade,opacity};
}

// Only the patterned part needs pixel storage. Water above it is a single
// colour per row. Both display buffers share this immutable layer while drawing.
struct FrameCache {
    static constexpr int first=116,rows=209-first;
    static constexpr size_t bytes=reef::W*rows*sizeof(Color);
    Color* bed=nullptr;
    Color water[reef::H]{};
    struct Buffer {
        Color* address=nullptr;
        reef::Coverage marks{};
    } buffers[2];
    reef::Coverage* active=nullptr;
    PrismView view{};
    int lift=0;
    Color tint=0,deep=0,shade=0;
    unsigned opacity=0;
    bool neon=false,valid=false,rebuild=false;

    void invalidate() {
        valid=false;active=nullptr;
        for(auto& b:buffers) b.address=nullptr;
    }

    // Called on the simulation thread before signalling either renderer.
    void prepare(Color* pixels,const Tank& tank,const UI& ui) {
        const PrismView next=ui.view();
        const bool glow=tank.eco.neon();
        const int rise=bedLift(ui.controls,next.margin(),ui.fullHeight());
        const auto [surface,floor,gravel,alpha]=background(tank);
        const int margin=next.margin();
        const bool changed=!valid || view.mode!=next.mode || view.inset!=next.inset ||
            view.dx!=next.dx || view.dy!=next.dy || lift!=rise || neon!=glow;
        rebuild=changed;
        const bool gravelChanged=changed || (!glow && (shade!=gravel || opacity!=alpha));
        if(gravelChanged || (!glow && (tint!=surface || deep!=floor))) {
            invalidate();
            view=next;lift=rise;neon=glow;
            tint=surface;deep=floor;shade=gravel;opacity=alpha;
            if(gravelChanged) {
                Art a(bed,first,rows);
                if(glow) {
                    std::fill_n(bed,reef::W*rows,0);
                    luminous::stones(a,margin);
                } else seabed(a,shade,opacity);
            }
            for(int y=0;y<reef::H;++y)
                water[y]=glow?0:reef::mix(tint,deep,std::clamp((y-32-margin)*255/(84-lift-margin),0,255));
            valid=true;
        }
        // History belongs to the actual allocation, including a retry
        // which may reuse the same buffer twice without swapping.
        auto& b=buffers[buffers[0].address && buffers[0].address!=pixels];
        if(b.address!=pixels) {
            b.address=pixels;
            b.marks.reset();
            std::fill_n(pixels,reef::W*reef::H,0);
        }
        active=&b.marks;
    }

    // The split is on a tile boundary. Each worker exclusively owns the
    // masks and pixels of its rows, including in the inverted view.
    void restore(reef::Canvas& pen,int top,int count) const {
        const int start=view.reflected()?reef::H-top-count:top;
        const int dx=view.mode==PrismView::Off?0:view.dx;
        const int dy=view.mode==PrismView::Off?0:view.dy;
        for(int y0=start;y0<start+count;y0+=reef::Coverage::height) {
            auto& mask=active->bits[y0/reef::Coverage::height];
            while(mask) {
                const int lo=__builtin_ctz(unsigned(mask));
                const int hi=lo+__builtin_ctz(~(unsigned(mask)>>lo));
                mask &= ~((1u<<hi)-1);
                const int x=std::max(pen.left(),lo*reef::Coverage::width-dx);
                const int end=std::min(pen.right(),hi*reef::Coverage::width-dx);
                if(end<=x) continue;
                const int bottom=std::min(pen.bottom(),y0+reef::Coverage::height-dy);
                for(int y=std::max(pen.top(),y0-dy);y<bottom;++y) {
                    const int j=y+lift-first;
                    auto dest=pen.address(x,y);
                    if(j>=0 && j<rows)
                        std::memcpy(dest,bed+j*reef::W+x,(end-x)*sizeof(Color));
                    else std::fill_n(dest,end-x,water[y]);
                }
            }
        }
        pen.track(active,start);
    }
};
}
