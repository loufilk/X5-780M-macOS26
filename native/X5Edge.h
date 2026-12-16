// SPDX-License-Identifier: MIT
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

static const char x5_edge_source[]=
    "#include <metal_stdlib>\n"
    "using namespace metal;\n"
    "static inline uint packed5(uint3 p){return p.x|(p.y<<5)|(p.z<<10);}\n"
    "kernel void x5edge(device uint4 *dst [[buffer(0)]],\n"
    "    uint3 g [[thread_position_in_grid]], uint3 b [[threadgroup_position_in_grid]],\n"
    "    uint3 t [[thread_position_in_threadgroup]], uint3 a [[threads_per_threadgroup]],\n"
    "    uint3 grid [[threads_per_grid]], uint3 count [[threadgroups_per_grid]]){\n"
    "    if(g.x>=32 || g.y>=18 || g.z>=10)return;\n"
    "    uint i=16+g.x+32*(g.y+18*g.z);\n"
    "    dst[i]=uint4(packed5(g),packed5(b),packed5(t)|(packed5(a)<<15),packed5(grid)|(packed5(count)<<15));\n"
    "}\n";
enum { X5_EDGE_N=6, X5_EDGE_PAD=256, X5_EDGE_BYTES=2*X5_EDGE_PAD+32*18*10*16 };
typedef struct {uint32_t grid[3],local[3];} X5EdgeShape;
static const X5EdgeShape x5_edge_shapes[X5_EDGE_N]={
    {{31,17,9},{8,4,2}}, {{23,13,7},{6,5,3}}, {{3,1,1},{8,4,2}},
    {{16,9,6},{4,3,2}}, {{17,9,6},{4,3,2}}, {{17,10,6},{4,3,2}}
};
static inline uint32_t x5_pack5(const uint32_t a[3]){return a[0]|(a[1]<<5)|(a[2]<<10);}
// One compact reference per output position. Compare guarded padding as well
// as the inside of the box, including the groups shorter than their nominal size.
static inline int x5_shape_match(const void *p,size_t bytes,const X5EdgeShape *s){
    if(!p || !s || bytes<X5_EDGE_BYTES)return 0;
    const unsigned maxGrid[3]={31,17,9};
    for(unsigned a=0;a<3;a++)
        if(!s->grid[a] || s->grid[a]>maxGrid[a] || !s->local[a] || s->local[a]>31)return 0;
    const uint8_t *src=(const uint8_t *)p;
    for(size_t i=0;i<X5_EDGE_PAD;i++)if(src[i]!=0xa5)return 0;
    for(size_t i=X5_EDGE_BYTES-X5_EDGE_PAD;i<bytes;i++)if(src[i]!=0xa5)return 0;
    uint32_t groups[3];
    for(unsigned i=0;i<3;i++)groups[i]=(s->grid[i]+s->local[i]-1)/s->local[i];
    for(unsigned z=0;z<10;z++)for(unsigned y=0;y<18;y++)for(unsigned x=0;x<32;x++){
        const uint32_t g[3]={x,y,z};
        uint32_t want[4];
        if(x<s->grid[0] && y<s->grid[1] && z<s->grid[2]){
            uint32_t b[3],t[3],a[3];
            for(unsigned i=0;i<3;i++){
                b[i]=g[i]/s->local[i];
                t[i]=g[i]%s->local[i];
                uint32_t rem=s->grid[i]-b[i]*s->local[i];
                a[i]=s->local[i]<rem?s->local[i]:rem;
            }
            want[0]=x5_pack5(g);want[1]=x5_pack5(b);
            want[2]=x5_pack5(t)|(x5_pack5(a)<<15);
            want[3]=x5_pack5(s->grid)|(x5_pack5(groups)<<15);
        }else memset(want,0xa5,sizeof want);
        if(memcmp(src+X5_EDGE_PAD+16*(x+32*(y+18*z)),want,sizeof want))return 0;
    }
    return 1;
}
static inline int x5_edge_match(const void *p,size_t bytes,unsigned which){
    return which<X5_EDGE_N && x5_shape_match(p,bytes,&x5_edge_shapes[which]);
}
