#pragma once
#include <stdint.h>
// bit 0 link active, bit 1 usable IPv4, bit 2 usable IPv6
static inline unsigned x5_address(unsigned flags,const uint8_t *p,unsigned bytes){
    if(!(flags&1) || !p)return flags;
    if(bytes==4 && p[0] && p[0]!=127 && p[0]<224 && !(p[0]==169 && p[1]==254))return flags|2;
    if(bytes==16 && (p[0]&0xe0)==0x20)return flags|4;
    return flags;
}
