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
