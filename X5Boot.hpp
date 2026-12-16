#pragma once
#include "X5Layout.h"
namespace x5 {
inline bool pspWords(const uint64_t *in,uint32_t count,uint32_t *out) {
    if(!in || !out || count!=7)return false;
    for(unsigned i=0;i<7;i++)if(in[i]>UINT32_MAX)return false;
    for(unsigned i=0;i<6;i++)out[i]=uint32_t(in[i+1]);
    return true;
}
inline bool pspSlot(uint32_t wptr,uint32_t ring,uint32_t frame,uint32_t counter,uint32_t &slot) {
    if(!frame || !ring || ring%frame || wptr>=ring || wptr%frame || counter==UINT32_MAX)return false;
    slot=wptr/frame;
    return true;
}
}
