#pragma once
#include <stddef.h>
#include <stdint.h>
#include "X5Layout.h"
static inline int x5_target(unsigned v,unsigned d,unsigned rev,unsigned sv,unsigned sd){
    return v<=UINT16_MAX && d<=UINT16_MAX && rev<=UINT8_MAX &&
        sv<=UINT16_MAX && sd<=UINT16_MAX && x5_gpu(v,d,rev,sv,sd);
}
static inline int x5_pixels(const uint8_t *p,size_t length,size_t width,size_t height,size_t pitch,int red){
    if(!p || !width || !height || width>pitch/4 || height>length/pitch)return 0;
    for(size_t y=0;y<height;y++)for(size_t x=0;x<width;x++){
        const uint8_t *q=p+pitch*y+4*x;
        if(q[0]!=(red?0:255) || q[1] || q[2]!=(red?255:0) || q[3]!=255)return 0;
    }
    return 1;
}

// Match the fragment pattern in probe.frag, including texel coordinates and BGRA order.
static inline int x5_pattern(const uint8_t *p,size_t length,size_t width,size_t height,size_t pitch,uint32_t frame){
    if(!p || !width || !height || width>pitch/4 || height>length/pitch)return 0;
    for(size_t y=0;y<height;y++)for(size_t x=0;x<width;x++){
        const uint8_t *q=p+pitch*y+4*x;
        if(q[0]!=(uint8_t)((x^y)+13u*frame) || q[1]!=(uint8_t)(y+31u*frame) ||
           q[2]!=(uint8_t)(x+17u*frame) || q[3]!=255)return 0;
    }
    return 1;
}

// uint2 per Metal thread. Validate each output, including the pipeline's SIMD width.
static inline int x5_compute(const uint32_t *p,size_t bytes,size_t n,unsigned simd){
    if(!p || !n || n>bytes/(2*sizeof *p) || n>UINT32_MAX || (simd!=32 && simd!=64))return 0;
    for(size_t i=0;i<n;i++){
        uint32_t v=(uint32_t)i;
        if(p[i*2]!=((v*1664525u+1013904223u)^(v>>3)) || p[i*2+1]!=simd)return 0;
    }
    return 1;
}
