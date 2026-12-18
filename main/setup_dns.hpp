// SPDX-License-Identifier: MIT
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace band::setup {
// One uncompressed IN question. Only the question is echoed, never EDNS options.
// The longest question plus an IPv4 answer occupies 12+255+4+16 bytes.
constexpr size_t dnsCapacity=287;
inline size_t dnsReply(uint8_t (&msg)[dnsCapacity],size_t length,uint32_t apAddress) {
    if (length<17 || length>sizeof(msg) || (msg[2]&0xfa) || msg[4]!=0 || msg[5]!=1) return 0;
    size_t pos=12;
    while (pos<length && msg[pos]) {
        const size_t label=msg[pos++];
        if (label>63 || pos+label>length) return 0;
        pos+=label;
    }
    if (pos>=12+255 || pos+5>length || msg[pos+3]!=0 || msg[pos+4]!=1) return 0;
    const bool ipv4=msg[pos+1]==0 && msg[pos+2]==1;
    pos+=5;
    msg[2]=0x84|(msg[2]&1); // Authoritative response, preserve RD.
    msg[3]=0;
    std::memset(msg+6,0,6);
    if (!ipv4) return pos;
    msg[7]=1;
    constexpr uint8_t record[]={0xc0,12,0,1,0,1,0,0,0,0,0,4}; // TTL zero
    std::memcpy(msg+pos,record,sizeof(record));
    pos+=sizeof(record);
    std::memcpy(msg+pos,&apAddress,sizeof(apAddress));
    return pos+sizeof(apAddress);
}
}
