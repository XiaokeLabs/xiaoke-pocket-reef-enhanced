// SPDX-License-Identifier: MIT
#pragma once
#include <cstring>
#include <string_view>
namespace band {
// Each cursor owns one row. Setup downloads and local lookups may overlap.
class PlaceRows {
    const unsigned char *next_;
    size_t remaining_, previous_=0;
    char line_[128]{};
public:
    PlaceRows(const char* data,size_t size):
        next_(reinterpret_cast<const unsigned char*>(data)),remaining_(size) {}
    bool complete() const {return !remaining_;}
    bool next(std::string_view& row) {
        if(remaining_<3) return false;
        const size_t shared=next_[0],suffix=next_[1],digits=next_[2];
        const size_t length=shared+suffix+digits,bytes=3+suffix+(digits+1)/2;
        if(shared>previous_ || !length || length>=sizeof(line_) || bytes>remaining_) return false;
        std::memcpy(line_+shared,next_+3,suffix);
        previous_=shared+suffix;
        constexpr char symbols[]="0123456789.,-\t";
        for(size_t i=0;i<digits;++i) {
            unsigned pair=next_[3+suffix+i/2],key=i%2 ? pair&15 : pair>>4;
            if(key>=sizeof(symbols)-1) return false;
            line_[previous_+i]=symbols[key];
        }
        line_[length]=0;
        row={line_,length};
        next_+=bytes;remaining_-=bytes;
        return true;
    }
    template<class Send> bool stream(Send send) {
        char buffer[1024];
        size_t used=0;
        std::string_view row;
        while(next(row)) {
            if(used+row.size()+1>sizeof(buffer)) {
                if(!send(buffer,used)) return false;
                used=0;
            }
            std::memcpy(buffer+used,row.data(),row.size());
            used+=row.size();buffer[used++]='\n';
        }
        return complete() && (!used || send(buffer,used));
    }
};
}
