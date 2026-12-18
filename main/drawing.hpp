#pragma once
#include "prism.hpp"
#include "glyphs.hpp"
#include <string_view>
namespace band {
using reef::rgb;
using Color=uint16_t;
struct Art {
    reef::Canvas pen;
    bool neon=false,wire=false;
    static constexpr float cyberScale=1.10f;
    float animalScale() const {return neon?cyberScale:1.f;}
    // Keep UI contrast, safety colours and black/white QR modules intact.
    Color accent(Color c) const {
        if(wire) return c;
        if(!neon || !c || c==prism::white) return c;
        if(c==prism::panel) return rgb(1,4,14);
        if(c==prism::selected) return rgb(20,42,85);
        const unsigned r=c>>11,g=(c>>6)&31,b=c&31;
        if(r>=26 && g>=25 && b>=22) return rgb(190,247,255);
        if(r>g+3 && r>b) return reef::mix(c,rgb(255,87,176),136);
        if(g>r && g>b) return reef::mix(c,rgb(33,238,197),110);
        return reef::mix(c,rgb(62,143,255),63);
    }
    explicit Art(Color* data,int top=0,int rows=reef::H) {pen.bind(data,reef::W,top,rows);}
    Art translated(int x,int y) const {
        Art result=*this;
        result.pen.translate(x,y);
        return result;
    }
    void rect(int x,int y,int w,int h,Color color) {
        const auto tone=accent(color);
        if(wire && w>2 && h>2) {
            pen.fillRect(x,y,w,h,reef::mix(0,tone,32));
            pen.fillRect(x,y,w,1,tone);pen.fillRect(x,y+h-1,w,1,tone);
            pen.fillRect(x,y,1,h,tone);pen.fillRect(x+w-1,y,1,h,tone);
        } else pen.fillRect(x,y,w,h,tone);
    }
    void line(float x,float y,float u,float v,Color color,float width=1) {
        if(neon) pen.glowLine(x,y,u,v,accent(color),std::min(width,wire?1.15f:1.f));
        else pen.drawLine(x,y,u,v,color,width);
    }
    void oval(int x,int y,int rx,int ry,Color c) {
        // The band uses dark pupils and an unbroken luminous rim. Mask
        // scenery under the eyes, including the top and bottom arcs.
        if(wire && c && rx>=3 && ry>=3) {
            const float scale=float(rx)/ry;
            const auto core=reef::mix(c,prism::white,140),inside=reef::mix(0,c,21);
            for(int j=std::max(-ry-2,pen.top()-y);j<=std::min(ry+2,pen.bottom()-1-y);++j) {
                const float dy=j*scale;
                for(int i=-rx-2;i<=rx+2;++i) {
                    const float d2=i*i+dy*dy;
                    if(d2>(rx+2)*(rx+2)) continue;
                    const float d=std::sqrt(d2)-rx,k=std::abs(d);
                    if(d<=0) pen.drawPixel(x+i,y+j,inside);
                    if(k<.55f) pen.drawPixel(x+i,y+j,core);
                    else if(k<2) pen.drawPixel(x+i,y+j,c,unsigned((2-k)*150));
                }
            }
            return;
        }
        for (int j=std::max(-ry,pen.top()-y);j<=std::min(ry,pen.bottom()-1-y);++j) {
            float extent=rx*std::sqrt(std::max(0.f,1.f-(float(j)*j)/(ry*ry)));
            int edge=int(extent);
            if(wire && !c) pen.fillRect(x-edge,y+j,2*edge+1,1,0);
            else if(neon && rx>=3 && ry>=3 && edge>=2 && std::abs(j)<ry) {
                pen.fillRect(x-edge,y+j,2*edge+1,1,reef::mix(0,accent(c),36));
                const auto core=reef::mix(accent(c),prism::white,105);
                pen.drawPixel(x-edge,y+j,core);pen.drawPixel(x+edge,y+j,core);
            } else rect(x-edge,y+j,2*edge+1,1,c);
            int alpha=int((extent-edge)*255);
            if(alpha) {pen.drawPixel(x-edge-1,y+j,c,alpha);pen.drawPixel(x+edge+1,y+j,c,alpha);}
        }
    }
    void tri(float x,float y,float u,float v,float a,float b,Color c) {
        if(wire) {
            line(x,y,u,v,c);line(u,v,a,b,c);line(a,b,x,y,c);return;
        }
        const int top=std::max(pen.top(),int(std::ceil(std::min({y,v,b}))));
        const int bottom=std::min(pen.bottom()-1,int(std::floor(std::max({y,v,b}))));
        for(int row=top;row<=bottom;++row) {
            float lo=10000,hi=-10000;
            auto edge=[&](float x1,float y1,float x2,float y2) {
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
