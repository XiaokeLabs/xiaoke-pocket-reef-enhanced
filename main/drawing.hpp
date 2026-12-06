#pragma once
#include "prism.hpp"
#include "glyphs.hpp"
#include <string_view>
namespace band {
using reef::rgb;
using Color=uint16_t;
struct Art {
    reef::Canvas pen;
    Color* pixels;
    explicit Art(Color* data):pixels(data) {pen.bind(data,240);}
    void rect(int x,int y,int w,int h,Color color) {
        int a=std::max(x,0),b=std::min(240,x+w);
        if (a>=b) return;
        for(int row=std::max(y,0);row<std::min(240,y+h);++row) std::fill(pixels+row*240+a,pixels+row*240+b,color);
    }
    void line(float x,float y,float u,float v,Color color,float width=1) {pen.drawLine(x,y,u,v,color,width);}
    void oval(int x,int y,int rx,int ry,Color c) {
        for (int j=-ry;j<=ry;++j) {
            float extent=rx*std::sqrt(std::max(0.f,1.f-(float(j)*j)/(ry*ry)));
            int edge=int(extent);
            rect(x-edge,y+j,2*edge+1,1,c);
            int alpha=int((extent-edge)*255);
            if(alpha) {pen.drawPixel(x-edge-1,y+j,c,alpha);pen.drawPixel(x+edge+1,y+j,c,alpha);}
        }
    }
    void tri(int x,int y,int u,int v,int a,int b,Color c) {
        for(int row=std::min({y,v,b});row<=std::max({y,v,b});++row) {
            float lo=10000,hi=-10000;
            auto edge=[&](int x1,int y1,int x2,int y2) {
                if(y1==y2 || row<std::min(y1,y2) || row>std::max(y1,y2)) return;
                float at=x1+float(row-y1)*(x2-x1)/(y2-y1);lo=std::min(lo,at);hi=std::max(hi,at);
            };
            edge(x,y,u,v);edge(u,v,a,b);edge(a,b,x,y);
            if(lo<=hi) rect(int(std::ceil(lo)),row,int(std::floor(hi))-int(std::ceil(lo))+1,1,c);
        }
        line(x,y,u,v,c);line(u,v,a,b,c);line(a,b,x,y,c);
    }
    void text(int x,int y,std::string_view str,Color color) {
        for(size_t i=0;i<str.size();) {
            unsigned lead=uint8_t(str[i++]),cp=lead;
            int extra=lead<128?0:lead<224?1:2;
            if(extra) cp=lead&(extra==1?31:15);
            while(extra-- && i<str.size()) cp=(cp<<6)|(uint8_t(str[i++])&63);
            const auto* g=std::lower_bound(std::begin(glyphs),std::end(glyphs),cp,[](const Glyph& e,unsigned k){return e.code<k;});
            if(g==std::end(glyphs) || g->code!=cp) continue;
            for(int row=0;row<16;++row) for(int col=0;col<14;++col) {
                uint8_t pair=g->ink[row*7+col/2];
                unsigned coverage=col%2 ? pair&15 : pair>>4;
                if(coverage) pen.drawPixel(x+col,y+row,color,coverage*17);
            }
            x+=g->advance;
        }
    }
};
}
