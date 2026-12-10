#pragma once
#include "prism.hpp"
#include "glyphs.hpp"
#include <string_view>
namespace band {
using reef::rgb;
using Color=uint16_t;
struct Art {
    reef::Canvas pen;
    explicit Art(Color* data,int top=0,int rows=reef::H) {pen.bind(data,reef::W,top,rows);}
    void rect(int x,int y,int w,int h,Color color) {
        pen.fillRect(x,y,w,h,color);
    }
    void line(float x,float y,float u,float v,Color color,float width=1) {pen.drawLine(x,y,u,v,color,width);}
    void oval(int x,int y,int rx,int ry,Color c) {
        for (int j=std::max(-ry,pen.top()-y);j<=std::min(ry,pen.bottom()-1-y);++j) {
            float extent=rx*std::sqrt(std::max(0.f,1.f-(float(j)*j)/(ry*ry)));
            int edge=int(extent);
            rect(x-edge,y+j,2*edge+1,1,c);
            int alpha=int((extent-edge)*255);
            if(alpha) {pen.drawPixel(x-edge-1,y+j,c,alpha);pen.drawPixel(x+edge+1,y+j,c,alpha);}
        }
    }
    void tri(int x,int y,int u,int v,int a,int b,Color c) {
        for(int row=std::max(pen.top(),std::min({y,v,b}));row<=std::min(pen.bottom()-1,std::max({y,v,b}));++row) {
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
    static const Glyph& glyph(std::string_view str,size_t& i) {
        unsigned lead=uint8_t(str[i++]),cp=lead;
        int extra=lead<128?0:lead<224?1:lead<240?2:3;
        if(extra) cp=lead&(0x7f>>(extra+1));
        while(extra>0 && i<str.size() && (uint8_t(str[i])&0xc0)==0x80) {
            cp=(cp<<6)|(uint8_t(str[i++])&63);--extra;
        }
        const auto compare=[](const Glyph& e,unsigned k){return e.code<k;};
        const auto* g=std::lower_bound(std::begin(glyphs),std::end(glyphs),cp,compare);
        return !extra && g!=std::end(glyphs) && g->code==cp?*g:
               *std::lower_bound(std::begin(glyphs),std::end(glyphs),unsigned('?'),compare);
    }
    static int textWidth(std::string_view str,int cap=reef::W) {
        int length=0;
        for(size_t i=0;i<str.size();) {
            const auto& g=glyph(str,i);
            if(length+g.advance>cap) break;
            length+=g.advance;
        }
        return length;
    }
    void text(int x,int y,std::string_view str,Color color,int cap=reef::W) {
        const int right=x+cap;
        for(size_t i=0;i<str.size();) {
            const auto& g=glyph(str,i);
            if(x+g.advance>right) break;
            for(int row=std::max(0,pen.top()-y);row<std::min(16,pen.bottom()-y);++row) for(int col=0;col<14;++col) {
                uint8_t pair=g.ink[row*7+col/2];
                unsigned coverage=col%2 ? pair&15 : pair>>4;
                if(coverage) pen.drawPixel(x+col,y+row,color,coverage*17);
            }
            x+=g.advance;
        }
    }
    void centered(int center,int y,std::string_view str,Color color,int cap) {
        text(center-textWidth(str,cap)/2,y,str,color,cap);
    }
};
}
