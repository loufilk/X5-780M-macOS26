#pragma once
#include "X5Regions.h"
namespace x5 {
// Only after successful decoder + transport close. Never release a ring or retry a
// failed session. The same live client retains the exclusive lease throughout.
template<class Backend,class Check>
bool recycle(Backend &io, X5Region pool, Check idle){
    if(pool.offset!=X5_VIDEO_BEGIN || pool.bytes<X5_VIDEO_MIN || pool.bytes>X5_VIDEO_MAX ||
       (pool.bytes&(X5_PAGE-1)) || !idle())return false;
    const uint32_t zeros[256]={};
    uint32_t check[256];
    for(uint64_t i=0;i<pool.bytes;i+=1024){
        if((i%(1<<20)==0 && !idle()) || io.writeVramDwords(pool.offset+i,zeros,256))return false;
    }
    if(io.flushHdp() || !idle())return false;
    for(uint64_t i=0;i<pool.bytes;i+=1024){
        if(io.readVramDwords(pool.offset+i,check,256))return false;
        for(auto v:check)if(v)return false;
    }
    return idle();
}
inline bool encodeShape(unsigned w,unsigned h,unsigned n,unsigned rate,bool ten,bool hevc){
    return n && n<=600 && rate && rate<=120 && w>=16 && w<=3840 && h>=16 && h<=2160 &&
           !((w|h)&1) && (!ten || hevc);
}
}
