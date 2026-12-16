// SPDX-License-Identifier: MIT
#pragma once
#include <stdint.h>
#include <string.h>
// Translate NVMTL's thread/group bases into the two-uvec4 DispatchRegion
// of metal2vulkan. Only full, uniform workgroups with no dynamic offset.
static inline int x5_air_region(const uint32_t src[12],const uint32_t local[3],uint32_t dst[16]){
    if(!src || !local || !dst)return 0;
    uint32_t words[16]={0};
    for(unsigned i=0;i<3;i++){
        const uint32_t n=local[i],threads=src[i],base=src[6+i],groups=src[9+i];
        if(!n || n>1024 || !threads || threads%n || groups!=threads/n ||
           base>=groups || src[3+i]!=base*n)return 0;
        words[i]=base;words[3]|=(n-1)<<(10*i);words[4+i]=threads;
    }
    memcpy(dst,words,sizeof words);
    return 1;
}

// Validate one exact dispatchThreads region. The nominal dimensions encode
// thread origins, while the specialized pipeline covers just the edge size.
// No inferred address, slot offset or device pointer enters these constants.
static inline int x5_air_part(const uint32_t src[12],const uint32_t nominal[3],
                              const uint32_t actual[3],const uint32_t count[3],uint32_t dst[16]){
    if(!src || !nominal || !actual || !count || !dst)return 0;
    uint32_t words[16]={0},product=1;
    for(unsigned i=0;i<3;i++){
        const uint32_t l=nominal[i],n=src[i],b=src[6+i],a=actual[i],c=count[i];
        if(!l || l>1024/product || !n || !a || !c)return 0;
        product*=l;
        uint32_t full=n/l,tail=n%l;
        if(src[9+i]!=full+(tail!=0) || b>full || src[3+i]!=b*l)return 0;
        if(a==l){
            if(c>full-b)return 0;
        }else if(!tail || a!=tail || b!=full || c!=1)return 0;
        words[i]=b;words[3]|=(l-1)<<(10*i);words[4+i]=n;
    }
    memcpy(dst,words,sizeof words);
    return 1;
}
