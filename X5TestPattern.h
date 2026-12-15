#pragma once
#include <stdint.h>
#include <stddef.h>
static inline uint16_t x5_level(unsigned frame,unsigned x,unsigned ten,unsigned chroma){
    const unsigned code=chroma?128:((x/80+frame)&1)?210:32;
    return (uint16_t)(ten?code<<8:code);
}
static inline int x5_pattern(void *p,size_t pitch,size_t h,unsigned frame,unsigned ten,unsigned uv){
    if(!p || ten>1 || uv>1 || pitch<640*(1+ten) || h!=(uv?180:360) || pitch>SIZE_MAX/h)return 0;
    if(ten && ((pitch|(uintptr_t)p)&1))return 0;
    for(size_t y=0;y<h;y++){
        uint8_t *row=(uint8_t*)p+pitch*y;
        for(unsigned x=0;x<640;x++){
            uint16_t v=x5_level(frame,x,ten,uv);
            if(ten)((uint16_t*)row)[x]=v;else row[x]=(uint8_t)v;
        }
    }
    return 1;
}
