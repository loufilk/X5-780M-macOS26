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

// Per-frame scissor and padded staging memory shared by both native probes.
// Frame IDs 0..15 clear, 16..31 draw. All rectangles use top-left coordinates.
typedef struct {uint32_t x,y,w,h;} X5Clip;
enum { X5_WIDTH=256, X5_HEIGHT=144, X5_STRIDE=1280, X5_OFFSET=256,
       X5_IMAGE_BYTES=X5_STRIDE*X5_HEIGHT, X5_BYTES=X5_IMAGE_BYTES+2*X5_OFFSET };
static inline X5Clip x5_clip(uint32_t frame){
    static const X5Clip clips[16]={
        {0,0,256,144},{0,0,1,1},{255,143,1,1},{0,143,256,1},
        {255,0,1,144},{0,0,128,72},{128,72,128,72},{1,1,254,142},
        {31,17,193,107},{0,0,256,144},{3,4,7,11},{63,31,129,65},
        {192,0,64,144},{0,0,256,72},{0,72,256,72},{0,0,256,144}
    };
    return clips[frame&15];
}
static inline int x5_guard(const uint8_t *bytes,size_t n){
    for(size_t i=0;i<n;++i)if(bytes[i]!=0xa5)return 0;
    return 1;
}
static inline int x5_frame(const uint8_t *p,size_t n,uint32_t frame){
    if(!p || n<X5_BYTES || frame>=32 || !x5_guard(p,X5_OFFSET) ||
       !x5_guard(p+X5_OFFSET+X5_IMAGE_BYTES,X5_OFFSET))return 0;
    X5Clip c=x5_clip(frame);
    for(unsigned y=0;y<X5_HEIGHT;++y){
        const uint8_t *row=p+X5_OFFSET+y*X5_STRIDE;
        if(!x5_guard(row+X5_WIDTH*4,X5_STRIDE-X5_WIDTH*4))return 0;
        for(unsigned x=0;x<X5_WIDTH;++x){
            const uint8_t *q=row+4*x;
            if(q[3]!=255)return 0;
            if(frame>=16 && x>=c.x && x<c.x+c.w && y>=c.y && y<c.y+c.h){
                if(q[0]!=(uint8_t)((x^y)+13u*frame) || q[1]!=(uint8_t)(y+31u*frame) ||
                   q[2]!=(uint8_t)(x+17u*frame))return 0;
            }else if(q[0]!=(frame&1?0:255) || q[1] || q[2]!=(frame&1?255:0))return 0;
        }
    }
    return 1;
}

// Disjoint upload source and readback destination. Padding is never copied.
static inline uint8_t x5_lane(unsigned i,unsigned x,unsigned y,unsigned lane){
    return (uint8_t)((i*71u + x*5u + y*11u + lane*43u) ^ (x*y+lane*29u));
}
static inline void x5_seed_upload(uint8_t *data,unsigned frame){
    for(unsigned y=0;y<X5_HEIGHT;++y)for(unsigned x=0;x<X5_WIDTH;++x)
        for(unsigned channel=0;channel<4;channel++)
            data[X5_OFFSET+y*X5_STRIDE+4*x+channel]=x5_lane(frame,x,y,channel);
}
static inline int x5_roundtrip(const uint8_t *src,const uint8_t *dst,size_t n,unsigned frame){
    if(!src || !dst || src==dst || n<X5_BYTES)return 0;
    for(unsigned j=0;j<X5_BYTES;j++){
        uint8_t expected=0xa5;
        if(j>=X5_OFFSET && j-X5_OFFSET<X5_IMAGE_BYTES){
            unsigned off=j-X5_OFFSET,row=off/X5_STRIDE,within=off%X5_STRIDE;
            if(within<4*X5_WIDTH)expected=x5_lane(frame,within/4,row,within%4);
        }
        if(src[j]!=expected || dst[j]!=expected)return 0;
    }
    return 1;
}
