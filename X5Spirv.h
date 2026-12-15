#pragma once
#include <stdint.h>
#include <string.h>
static inline uint32_t x5_word(const unsigned char *p,size_t i){
    uint32_t v;memcpy(&v,p+i*4,4);return v;
}
// Structural check of the cached instruction stream, independent of pointer alignment.
static inline int x5_spirv_cacheable(const void *data,size_t bytes){
    const unsigned char *p=(const unsigned char *)data;
    if(!p || bytes<24 || bytes%4 || x5_word(p,0)!=0x07230203u || !x5_word(p,3) ||
       x5_word(p,3)>0x3fffffu || x5_word(p,4)!=0)return 0;
    size_t n=bytes/4;
    for(size_t i=5;i<n;){
        uint32_t length=x5_word(p,i)>>16;
        if(!length || length>n-i)return 0;
        i+=length;
    }
    return 1;
}
