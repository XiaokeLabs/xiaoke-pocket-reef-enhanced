// SPDX-License-Identifier: MIT
#pragma once
#include "habitat.hpp"

namespace band {
// Save positions in tank coordinates, independent of the prism aperture.
// Each sediment column retains its landing X. Leaf piles span five pixels.
// Each glass cell owns twelve stable specks so a partial wipe leaves holes.
struct Deposits {
    std::array<uint8_t,240> bottom{};
    std::array<uint8_t,48> leaves{};
    std::array<uint16_t,36> glass{};

    static int floorY(int x) { return 201+(7*x)%4; }
    static int leafX(int i) { return i*5+2; }
    static int column(int z,int tile) { return 40+z*80+(tile%3-1)*22; }
    static int speckX(int z,int tile,int k) { return column(z,tile)+(13*k+7*tile+5*z)%17-8; }
    static int speckY(int tile,int k) { return 70+31*(tile/3)+(7*k+19*tile)%27; }
    static int count(uint16_t bits) {
        int n=0;
        for(;bits;bits&=bits-1) ++n;
        return n;
    }
    template<size_t N>
    static int total(const std::array<uint8_t,N>& data,int z) {
        int amount=0;
        for(int i=z*int(N/3);i<(z+1)*int(N/3);++i) amount+=data[i];
        return amount;
    }
    void shed(Habitat& care,int x) {
        const int i=std::clamp(x,0,239)/5;
        auto& b=care.bed[i/16];
        if(b.leaves<100) {++b.leaves;++leaves[i];}
    }
    void decompose(Habitat& care,int z) {
        auto begin=leaves.begin()+z*16;
        auto pile=std::max_element(begin,begin+16);
        if(!*pile) return;
        auto& b=care.bed[z];--*pile;--b.leaves;
        int n=std::min(100-b.dirt,3);
        bottom[leafX(int(pile-leaves.begin()))]+=n;b.dirt+=n;
    }
    // Legacy saves only recorded totals. Reconstruct them once, then retain
    // every position through changes in biomass and visits from the cleaners.
    template<size_t N>
    static void match(std::array<uint8_t,N>& data,int z,int goal,int location,int portion) {
        int delta=goal-total(data,z);
        auto first=data.begin()+z*(N/3);
        while(delta<0) {
            auto it=std::max_element(first,first+N/3);
            const int removed=std::min(int(*it),-delta);
            *it-=removed;delta+=removed;
        }
        for(int i=0;delta>0;++i) {
            int n=std::min(delta,portion);
            first[(location+17*i)%(N/3)]+=n;
            delta-=n;
        }
    }
    template<class Ecosystem>
    void sync(const Habitat& care,const Ecosystem& eco) {
        for(int z=0;z<3;++z) {
            const auto b=care.bed[z];
            match(bottom,z,b.dirt,26,5);
            match(leaves,z,b.leaves,8,1);
            for(int tile=0;tile<12;++tile) {
                auto& bits=glass[12*z+tile];
                int goal=eco.plants[z].cells[tile];
                int delta=goal-count(bits);
                while(delta<0) {bits&=bits-1;++delta;}
                for(int k=0;k<12 && delta>0;++k)
                    if(!(bits&(1u<<k))) {bits|=1u<<k;--delta;}
            }
        }
    }
    template<class Ecosystem>
    bool valid(const Habitat& care,const Ecosystem& eco) const {
        for(int z=0;z<3;++z) {
            if(total(bottom,z)!=care.bed[z].dirt || total(leaves,z)!=care.bed[z].leaves ||
               eco.plants[z].cover()!=care.bed[z].film) return false;
            for(int k=0;k<12;++k) {
                auto mask=glass[12*z+k];
                if(mask>4095 || count(mask)!=eco.plants[z].cells[k]) return false;
            }
        }
        return true;
    }
};

}
