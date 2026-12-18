// SPDX-License-Identifier: MIT
#pragma once
#include "canvas.hpp"

namespace band {
// All offsets are measured as seen from the front of the prism. The LCD
// receives the inverse reflection, including the vertical offset.
struct PrismView {
    enum Mode : uint8_t { Off, Reflected, Direct };
    uint8_t mode=Off, inset=12;
    int8_t dx=0,dy=0;
    static constexpr int maxInset=20;
    bool valid() const {
        return mode<=Direct && inset<=maxInset && std::abs(int(dx))<=inset && std::abs(int(dy))<=inset;
    }
    int margin() const {return mode==Off?0:inset;}
    int size() const {return reef::W-2*margin();}
    int left() const {return mode==Off?0:margin()+dx;}
    int top() const {return mode==Off?0:margin()+dy;}
    bool reflected() const {return mode==Reflected;}
    bool touch(int& x,int& y) const {
        if(mode==Off) return true;
        if(reflected()) y=reef::H-1-y;
        x-=dx;y-=dy;
        return x>=inset && x<reef::W-inset && y>=inset && y<reef::H-inset;
    }
};
static_assert(sizeof(PrismView)==4);

struct Calibration {
    enum Field { Direction, Size, Horizontal, Vertical, Profile };
    PrismView profiles[2]{};
    uint8_t profile=0;
    void choose(PrismView current,const PrismView* saved,int active) {
        profiles[0]=saved[0];profiles[1]=saved[1];
        profile=active;
        if(current.mode!=PrismView::Off) profiles[active]=current;
        begin(profiles[active]);field=Profile;
    }
    PrismView draft{};
    Field field=Direction;
    void begin(PrismView saved) {
        draft=saved;
        if(draft.mode==PrismView::Off) draft.mode=PrismView::Reflected;
        field=Direction;
    }
    void adjust(int delta,bool wrap) {
        const auto change=[&](int n,int lo,int hi,int step) {
            n+=step;
            return wrap && n>hi?lo:wrap && n<lo?hi:std::clamp(n,lo,hi);
        };
        const int limit=draft.inset;
        switch(field) {
        case Profile: profile^=1;draft=profiles[profile];break;
        case Direction: draft.mode=(draft.mode+3+delta)%3;break;
        case Size:
            // One step changes each border by one physical pixel.
            draft.inset=change(limit,0,PrismView::maxInset,-delta);
            draft.dx=std::clamp<int>(draft.dx,-draft.inset,draft.inset);
            draft.dy=std::clamp<int>(draft.dy,-draft.inset,draft.inset);
            break;
        case Horizontal: draft.dx=change(draft.dx,-limit,limit,delta);break;
        case Vertical: draft.dy=change(draft.dy,-limit,limit,delta);break;
        }
    }
    bool lastField() const {
        return draft.mode==PrismView::Off || field==Vertical || (field==Size && !draft.inset);
    }
    bool confirm() {
        if(field==Profile) {field=Direction;return false;}
        if(lastField()) return true;
        field=Field(int(field)+1);
        return false;
    }
};
}
