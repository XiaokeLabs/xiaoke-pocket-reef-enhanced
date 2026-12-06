#pragma once
#include <cstddef>
#include <cstdint>
namespace band {
// A relative level from a fixed-exposure grayscale frame, never interpreted as lux.
inline int relativeLight(const uint8_t* frame,size_t size,int* bias=nullptr) {
    if(bias) *bias=0;
    if(!frame || size!=96*96) return -1;
    int left=0,right=0,n=0;
    for(int y=4;y<96;y+=8) for(int x=4;x<96;x+=8) {(x<48?left:right)+=frame[y*96+x];++n;}
    const int sum=left+right;
    if(bias && sum>n*8) *bias=(right-left)*100/sum;
    return (sum*100+n*127)/(n*255);
}
}
