#pragma once
#include <stdint.h>
// Keep existing 5 s / 60 s defaults and shape the ten-budget upper bound.
static inline long x5_budget_ms(const char *text,int window_server){
    long fallback=window_server?5000:60000;
    if(!text || !*text)return fallback;
    uint32_t n=0;
    for(unsigned i=0;text[i];i++){
        if(i>=6 || text[i]<'0' || text[i]>'9')return fallback;
        n=n*10u+(unsigned)(text[i]-'0');
        if(n>60000u)return fallback;
    }
    return n?(long)n:fallback;
}
static inline long x5_slice_ms(long budget,long spent){
    if(budget<1 || budget>60000 || spent<0 || spent>=10*budget)return 0;
    const long slice=budget<250?500:budget*2;
    const long left=budget*10-spent;
    return slice<left?slice:left;
}
