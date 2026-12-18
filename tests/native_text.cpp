// SPDX-License-Identifier: MIT
#include "screen.hpp"
#include "play.hpp"
#include <fstream>
#include <cassert>
#include <iostream>
#include <numeric>
using namespace band;
int main(int argc,char**argv) {
    assert(argc==3);
    std::ifstream data(argv[1]);std::string command;
    Tank tank;UI ui;NetworkView net;Climate c;
    c.weather={Sky::Clear,243,true};
    tank.setAuto(false);
    ui.controls=controlMode(UpKey|DownKey|BackKey);
    ui.prismView={PrismView::Reflected,12,0,0};
    int count=0;
    while(std::getline(data,command)) {
        assert(play::apply(tank,command)==std::string_view("ok"));
        ++count;
    }
    assert(count==3 && tank.floatingText.valid());
    std::array<Color,240*240> all{},base{},strips{};
    for(int i=0;i<12;++i)tank.advance(.25f,c);
    frame(all.data(),tank,c,net,ui,-1);
    for(int top=0;top<240;top+=13) {
        const size_t rows=std::min(13,240-top);
        frame(strips.data()+top*240,tank,c,net,ui,-1,top,rows);
    }
    assert(all==strips);
    tank.floatingText={};
    frame(base.data(),tank,c,net,ui,-1);
    assert(std::inner_product(all.begin(),all.end(),base.begin(),0,std::plus<>(),std::not_equal_to<>())>100);
    std::ofstream out(argv[2],std::ios::binary);
    out<<"P6\n240 240\n255\n";
    for(int row=239;row>=0;--row) for(int col=0;col<240;++col) {
        const Color px=all[row*240+col];
        out.put(((px>>11)&31)*255/31);out.put(((px>>5)&63)*255/63);out.put((px&31)*255/31);
    }
    std::cout<<"PASS 3 browser-produced text masks at native size with matching stripped and full-frame prism rendering\n";
}
