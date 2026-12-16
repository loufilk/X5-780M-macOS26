// SPDX-License-Identifier: MIT
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
// Metal expectation for mip 1. Compare against the independent Vulkan
// generator in native/Volume.hpp, including unused input and row padding.
enum { X5_BLIT_LENGTH=16384, X5_BLIT_INPUT=256, X5_BLIT_OUTPUT=8448 };
typedef struct { unsigned inPitch,inRows,outPitch,outRows,rows,line; } X5BlitCase;
static inline X5BlitCase x5_blit_case(unsigned n){
    static const X5BlitCase cases[]={
        {80,12,112,12,11,52},{96,4,128,4,3,64},
        {80,12,112,12,11,52},{32,13,48,13,11,13},{0,0,0,0,0,0}
    };
    return cases[n<4?n:4];
}
static inline unsigned x5_blit_pattern(uint8_t *p,size_t len,unsigned n,int expected){
    if(!p || len!=X5_BLIT_LENGTH || n>=4)return 0;
    const X5BlitCase q=x5_blit_case(n);
    memset(p,0xcd,len);
    for(unsigned i=0;i<3*q.rows;i++){
        const unsigned layer=i/q.rows,y=i%q.rows;
        uint8_t *src=p+X5_BLIT_INPUT+q.inPitch*(layer*q.inRows+y);
        if(n==2){
            for(unsigned x=0;x<13;x++){
                const float depth=(float)(13*i+x+1)*(1.0f/512.0f);
                memcpy(src+4*x,&depth,sizeof depth);
            }
        }else{
            uint8_t value=(uint8_t)(n*17+layer*79+y*41);
            for(unsigned k=0;k<q.line;k++,value=(uint8_t)(value+23))src[k]=value;
        }
        if(expected)memcpy(p+X5_BLIT_OUTPUT+q.outPitch*(layer*q.outRows+y),src,q.line);
    }
    return 3*q.rows*q.line;
}
static inline int x5_blit_matches(const uint8_t *buf,size_t len,unsigned n){
    uint8_t expected[X5_BLIT_LENGTH];
    return buf && len==sizeof expected && x5_blit_pattern(expected,len,n,1) &&
        !memcmp(buf,expected,len);
}
