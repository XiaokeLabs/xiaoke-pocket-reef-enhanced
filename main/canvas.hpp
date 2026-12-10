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
class Canvas {
public:
    void bind(uint16_t *pixels, int stride, int top=0, int rows=H) {
        pixels_=pixels; stride_=stride; top_=top; bottom_=top+rows;
    }
    int top() const { return top_; }
    int bottom() const { return bottom_; }
    void fillScreen(uint16_t color) {
        fillRect(0,top_,W,bottom_-top_,color);
    }
    void fillRect(int x,int y,int w,int h,uint16_t color) {
        int left=std::max(x,0),right=std::min(x+w,W);
        if(left>=right) return;
        for(int row=std::max(y,top_);row<std::min(y+h,bottom_);++row)
            std::fill_n(pixels_+(row-top_)*stride_+left,right-left,color);
    }
    void fillRun(int index,int length,uint16_t color) {
        int first=std::max(index,top_*W),last=std::min(index+length,bottom_*W);
        if(first>=last) return;
        if(stride_==W) {
            std::fill_n(pixels_+first-top_*W,last-first,color);
            return;
        }
        while(first<last) {
            int x=first%W,y=first/W,count=std::min(W-x,last-first);
            fillRect(x,y,count,1,color);first+=count;
        }
    }
    void drawPixel(int x, int y, uint16_t color, unsigned opacity=255) {
        if (x>=0 && x<W && y>=top_ && y<bottom_) {
            auto& pixel=pixels_[(y-top_)*stride_+x];
            pixel=opacity==255 ? color : mix(pixel,color,opacity);
        }
    }
    void drawLine(float x0,float y0,float x1,float y1,uint16_t color,float weight=1) {
        const float dx=x1-x0,dy=y1-y0,d=dx*dx+dy*dy,r=weight*.5f;
        const int first=std::max(top_,int(std::floor(std::min(y0,y1)-r)));
        const int last=std::min(bottom_-1,int(std::ceil(std::max(y0,y1)+r)));
        for(int y=first;y<=last;++y)
            for(int x=std::floor(std::min(x0,x1)-r);x<=std::ceil(std::max(x0,x1)+r);++x) {
                const float step=d ? std::clamp(((x-x0)*dx+(y-y0)*dy)/d,0.f,1.f) : 0;
                const float ex=x-x0-step*dx,ey=y-y0-step*dy;
                const float a=std::clamp(r+.5f-std::sqrt(ex*ex+ey*ey),0.f,1.f);
                if(a>0) drawPixel(x,y,color,unsigned(a*255+.5f));
            }
    }
    void drawCircle(int cx,int cy,int r,uint16_t color) {
        for(int y=std::max(-r-1,top_-cy);y<=std::min(r+1,bottom_-1-cy);++y)
            for(int x=-r-1;x<=r+1;++x){
                const float a=std::max(0.f,1.f-std::fabs(std::sqrt(float(x*x+y*y))-r));
                if(a>0) drawPixel(cx+x,cy+y,color,unsigned(a*255+.5f));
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
    uint16_t *pixels_=nullptr;
    int stride_=0, top_=0, bottom_=H, x_=0, y_=0, scale_=1;
    uint16_t ink_=0xffff;
};
}
