#pragma once
#include <stdint.h>
namespace x5 {
static inline bool sameEngine(unsigned index,uint32_t engine,uint32_t &selected){
    if(!index)selected=engine;
    return selected==engine;
}
static inline bool canonicalSpan(uint64_t normalized,uint64_t bytes){
    const uint64_t half=uint64_t(1)<<47;
    return bytes && normalized>=65536 && normalized<2*half &&
           bytes<=half-(normalized&(half-1));
}
static inline bool validBuffers(const uint64_t *va,const uint32_t *dw,uint32_t n,uint32_t limit){
    if(!n || !va || !dw || n>limit)return false;
    for(uint32_t i=0;i<n;i++)
        if((va[i]&3) || !dw[i] || dw[i]>0xfffffu || !canonicalSpan(va[i],uint64_t(dw[i])*4))
            return false;
    return true;
}
}
