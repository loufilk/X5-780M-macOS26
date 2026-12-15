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
}
