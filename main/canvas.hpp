// SPDX-License-Identifier: MIT
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace reef {
constexpr int W = 240;
constexpr int H = 240;
constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
    return ((r & 248) << 8) | ((g & 252) << 3) | (b >> 3);
}
inline uint16_t mix(uint16_t base, uint16_t ink, unsigned a) {
    const unsigned b = 255 - a;
    return (((((base >> 11) * b + (ink >> 11) * a) + 127) / 255) << 11) |
           (((((base >> 5 & 63) * b + (ink >> 5 & 63) * a) + 127) / 255) << 5) |
            ((((base & 31) * b + (ink & 31) * a) + 127) / 255);
}
// Each bit covers 16 columns in an eight-row band. The two render
// workers never write to the same band.
struct Coverage {
    static constexpr int width=16,height=8;
    static_assert(W%width==0 && W/width<=16 && H%height==0);
    uint16_t bits[H/height]{};
    void reset() {for(auto& b:bits) b=(1u<<(W/width))-1;}
};
class Canvas {
public:
    void bind(uint16_t *pixels, int stride, int top=0, int rows=H) {
        pixels_=pixels; stride_=stride; base_=top_=top; bottom_=top+rows;
        origin_=left_=0;right_=W;grid_=nullptr;
    }
    uint16_t* address(int x,int y) const {return pixels_+((y-base_)*stride_+origin_+x);}
    void track(Coverage* grid,int start) {grid_=grid;start_=start;}
private:
    // Coordinates are already clipped. Convert local translations back
    // into unreflected panel coordinates before recording the footprint.
    void mark(int x,int y,int right,int bottom) {
        if(!grid_ || right<=x || bottom<=y) return;
        const auto mask=(1u<<((right-1+origin_)/Coverage::width+1))-(1u<<((x+origin_)/Coverage::width));
        const int end=(bottom-1-base_+start_)/Coverage::height;
        for(int i=(y-base_+start_)/Coverage::height;i<=end;++i) grid_->bits[i]|=mask;
    }
public:
    void translate(int x,int y) {
        origin_+=x;left_-=x;right_-=x;
        base_-=y;top_-=y;bottom_-=y;
    }
    void inset(int margin) {
        left_=std::max(left_,margin);right_=std::min(right_,W-margin);
        top_=std::max(top_,margin);bottom_=std::min(bottom_,H-margin);
    }
    void clipRect(int left,int top,int right,int bottom) {
        left_=std::max(left_,left);right_=std::min(right_,right);
        top_=std::max(top_,top);bottom_=std::min(bottom_,bottom);
    }
    int left() const { return left_; }
    int right() const { return right_; }
    int top() const { return top_; }
    int bottom() const { return bottom_; }
    // Leave half of the light behind the performers. Preserve the plants
    // at the foot of the stage and the fish above the instruments.
    void shadeStage(int start,int end) {
        mark(left_,std::max(start,top_),right_,std::min(end,bottom_));
        for(int y=std::max(start,top_);y<std::min(end,bottom_);++y) {
            auto* row=pixels_+(y-base_)*stride_+origin_+left_;
            const bool rim=y<start+12 || y>=end-13;
            for(int i=0;i<right_-left_;++i) {
                const unsigned half=(row[i]>>1)&0x7bef;
                row[i]=rim ? half+((half>>1)&0x7bef) : half;
            }
        }
    }
    void fillScreen(uint16_t color) {
        fillRect(0,top_,W,bottom_-top_,color);
    }
    void fillRect(int x,int y,int w,int h,uint16_t color) {
        int left=std::max(x,left_),right=std::min(x+w,right_);
        if(left>=right) return;
        mark(left,std::max(y,top_),right,std::min(y+h,bottom_));
        for(int row=std::max(y,top_);row<std::min(y+h,bottom_);++row)
            std::fill_n(pixels_+(row-base_)*stride_+(origin_+left),right-left,color);
    }
    void fillRun(int index,int length,uint16_t color) {
        int first=std::max(index,top_*W),last=std::min(index+length,bottom_*W);
        if(first>=last) return;
        if(!grid_ && stride_==W && left_==0 && right_==W && !origin_) {
            std::fill_n(pixels_+(first-base_*W),last-first,color);
            return;
        }
        while(first<last) {
            int x=first%W,y=first/W,count=std::min(W-x,last-first);
            fillRect(x,y,count,1,color);first+=count;
        }
    }
    void drawPixel(int x, int y, uint16_t color, unsigned opacity=255) {
        if (x>=left_ && x<right_ && y>=top_ && y<bottom_) {
            if(grid_) grid_->bits[(y-base_+start_)/Coverage::height]|=1u<<((x+origin_)/Coverage::width);
            put(x,y,color,opacity);
        }
    }
    void drawLine(float x0,float y0,float x1,float y1,uint16_t color,float weight=1,unsigned opacity=255) {
        segment<false>(x0,y0,x1,y1,color,weight,opacity);
    }
    void glowLine(float x0,float y0,float x1,float y1,uint16_t hue,float weight=1) {
        segment<true>(x0,y0,x1,y1,hue,std::min(1.2f,weight),255);
    }
private:
    void put(int x,int y,uint16_t color,unsigned opacity=255) {
        auto& pixel=*address(x,y);
        pixel=opacity==255?color:mix(pixel,color,opacity);
    }
    // Evaluate the luminous core and its coloured falloff in one pass.
    // No frame-sized bloom buffer or reads across the boundary of a strip.
    template<bool glow>
    void segment(float x0,float y0,float x1,float y1,uint16_t color,float weight,unsigned opacity) {
        const float dx=x1-x0,dy=y1-y0,d=dx*dx+dy*dy;
        const float radius=glow?weight*1.2f+.06f:weight*.5f;
        // Reserve the longer falloff for the strongest outlines only.
        const float r=radius+(glow && weight>1.04f?1.f:0.f);
        const uint16_t core=glow?mix(color,0xffff,weight>=.95f?125:72):color;
        const int first=std::max(top_,int(std::floor(std::min(y0,y1)-r)));
        const int last=std::min(bottom_-1,int(std::ceil(std::max(y0,y1)+r)));
        if(first>last) return;
        const int left=std::max(left_,int(std::floor(std::min(x0,x1)-r)));
        const int right=std::min(right_-1,int(std::ceil(std::max(x0,x1)+r)));
        mark(left,first,right+1,last+1);
        // Reject points outside the infinite line before doing the more
        // expensive segment projection. Keep a guard band for roundoff.
        const float band=(r+.51f)*(r+.51f)*d;
        const float inverse=glow && d>0?1.f/d:0;
        const float inner=radius+.5f;
        const float falloff=35.f/(2*inner+1);
        for(int y=first;y<=last;++y)
            for(int x=left;x<=right;++x) {
                const float cross=(x-x0)*dy-(y-y0)*dx;
                if(cross*cross>band) continue;
                const float dot=(x-x0)*dx+(y-y0)*dy;
                if constexpr(glow) {
                    // Interior distance from the cross product. Use the
                    // nearest cap at either end, including point strokes.
                    float dist;
                    if(dot>0 && dot<d) dist=cross*cross*inverse;
                    else {
                        const float ex=x-(dot>0?x1:x0),ey=y-(dot>0?y1:y0);
                        dist=ex*ex+ey*ey;
                    }
                    if(dist>(r+.5f)*(r+.5f)) continue;
                    const float coverage=dist<inner*inner?inner-std::sqrt(dist):0;
                    if(coverage>=1.56f) put(x,y,core);
                    else if(coverage>1.f) {
                        const unsigned hot=unsigned((coverage-1.f)*455);
                        put(x,y,mix(color,core,hot),158+(hot*97>>8));
                    } else {
                        // Falloff must not erase a neighbouring bright core.
                        auto& pixel=pixels_[(y-base_)*stride_+origin_+x];
                        const float fade=weight<=1.04f?coverage*158:
                            coverage>0?35+coverage*123:((r+.5f)*(r+.5f)-dist)*falloff;
                        const auto light=mix(0,color,unsigned(std::max(0.f,fade)));
                        pixel=std::max(pixel&0xf800,light&0xf800) |
                              std::max(pixel&0x07e0,light&0x07e0) |
                              std::max(pixel&0x001f,light&0x001f);
                    }
                } else {
                    const float step=dot<=0 || !d ? 0 : dot>=d ? 1 : dot/d;
                    const float ex=x-x0-step*dx,ey=y-y0-step*dy;
                    const float dist=ex*ex+ey*ey;
                    if(dist>inner*inner) continue;
                    const float a=std::clamp(inner-std::sqrt(dist),0.f,1.f);
                    if(a>0) put(x,y,color,unsigned(a*opacity+.5f));
                }
            }
    }
public:
    void drawSubpixel(float x,float y,uint16_t color,unsigned opacity=255) {
        const int ix=int(std::floor(x)),iy=int(std::floor(y));
        const float fx=x-ix,fy=y-iy;
        drawPixel(ix,iy,color,unsigned(opacity*(1-fx)*(1-fy)+.5f));
        if(fx>0) drawPixel(ix+1,iy,color,unsigned(opacity*fx*(1-fy)+.5f));
        if(fy>0) {
            drawPixel(ix,iy+1,color,unsigned(opacity*(1-fx)*fy+.5f));
            if(fx>0) drawPixel(ix+1,iy+1,color,unsigned(opacity*fx*fy+.5f));
        }
    }
    void drawCircle(float cx,float cy,float r,uint16_t color) {
        const int left=int(std::floor(cx-r-1)),right=int(std::ceil(cx+r+1));
        const int top=std::max(top_,int(std::floor(cy-r-1)));
        const int bottom=std::min(bottom_-1,int(std::ceil(cy+r+1)));
        const float inner=std::max(0.f,r-1.01f),outer=r+1.01f;
        for(int y=top;y<=bottom;++y)for(int x=std::max(left,left_);x<=std::min(right,right_-1);++x) {
            const float dx=x-cx,dy=y-cy,d=dx*dx+dy*dy;
            if(d<inner*inner || d>outer*outer) continue;
            const float a=1.f-std::fabs(std::sqrt(d)-r);
            if(a>0) drawPixel(x,y,color,unsigned(a*255+.5f));
        }
    }
    void setTextSize(int size) { scale_=size; }
    void setTextColor(uint16_t color) { ink_=color; }
    void setCursor(int x,int y) { x_=x; y_=y; }
    void print(const char *text) { while(*text) write(*text++); }
    void write(char c) {
        const auto line=[&](float x,float y,float u,float v) {
            drawLine(x_+x*scale_,y_+y*scale_,x_+u*scale_,y_+v*scale_,ink_,scale_==1 ? 1 : 1.55f);
        };
        switch(c) {
        case '>': line(1,1,4,3); line(4,3,1,5); break;
        case '<': line(4,1,1,3); line(1,3,4,5); break;
        case '(': line(3.75f,0,2.4f,1.8f); line(2.4f,1.8f,2.4f,4.3f); line(2.4f,4.3f,3.75f,6); break;
        case ')': line(1.25f,0,2.6f,1.8f); line(2.6f,1.8f,2.6f,4.3f); line(2.6f,4.3f,1.25f,6); break;
        case 'o': drawCircle(x_+2*scale_,y_+3*scale_,scale_,ink_); break;
        case 'Y': line(0,1,2.5f,3); line(5,1,2.5f,3); line(2.5f,3,2.5f,6); break;
        case '_': line(0,6,5,6); break;
        case '~': line(0,4,1.5f,2.5f); line(1.5f,2.5f,3.5f,4); line(3.5f,4,5,2.5f); break;
        default: break;
        }
        x_+=6*scale_;
    }
private:
    Coverage* grid_=nullptr;
    int start_=0;
    uint16_t *pixels_=nullptr;
    int stride_=0,base_=0,origin_=0,left_=0,right_=W,top_=0,bottom_=H;
    int x_=0,y_=0,scale_=1;
    uint16_t ink_=0xffff;
};
}
