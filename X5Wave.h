// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Based on the subgroup experiments in luuumi-dev/nullarc #50.
#pragma once
#include <stdint.h>
#include <string.h>
typedef struct { uint32_t size,groups,limit;int full; } X5Wave;
static inline uint32_t x5_wave_size(const char *v){
    return !v?0:!strcmp(v,"32")?32:!strcmp(v,"64")?64:0;
}
static inline int x5_wave_fit(X5Wave w,const uint32_t l[3],int linear){
    if((w.size!=32 && w.size!=64) || !l || !w.groups)return 0;
    uint32_t n=1;
    for(unsigned i=0;i<3;i++){
        if(!l[i] || l[i]>w.limit/n)return 0;
        n*=l[i];
    }
    uint32_t x=linear?n:l[0];
    return n/w.size+(n%w.size!=0)<=w.groups && x%w.size==0 && w.full;
}
