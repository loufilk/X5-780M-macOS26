// SPDX-License-Identifier: MIT
#pragma once
#include "X5Edge.h"
static const char x5_relay_source[]=
    "#include <metal_stdlib>\n"
    "using namespace metal;\n"
    "kernel void x5relay(device uint4 *dst [[buffer(0)]], uint3 g [[thread_position_in_grid]]) {\n"
    "    const uint m = g.x;\n"
    "    if (m >= 8 || g.y || g.z) return;\n"
    "    uint3 n = clamp(dst[8192].xyz, uint3(1), uint3(31,17,9));\n"
    "    uint3 k = clamp(dst[8193].xyz, uint3(1), uint3(8,5,3));\n"
    "    uint3 full = n/k;\n"
    "    uint3 tail = uint3((n%k)!=uint3(0));\n"
    "    uint x = (m&1) ? tail.x : full.x;\n"
    "    uint y = (m&2) ? tail.y : full.y;\n"
    "    uint z = (m&4) ? tail.z : full.z;\n"
    "    dst[8194+m] = uint4(x,y,z,0x58350000u+m);\n"
    "}\n";
enum { X5_RELAY_OFFSET=131072, X5_RELAY_RECORDS=8, X5_RELAY_SIZE=160 };
static inline int x5_relay_seed(void *ptr,size_t bytes,unsigned index) {
    if(!ptr || bytes<X5_RELAY_OFFSET+X5_RELAY_SIZE || index>=X5_EDGE_N)return 0;
    const X5EdgeShape *s=&x5_edge_shapes[index];
    uint32_t packet[40]={0};
    for(unsigned a=0;a<3;a++){packet[a]=s->grid[a];packet[a+4]=s->local[a];}
    memcpy((uint8_t *)ptr+X5_RELAY_OFFSET,packet,sizeof packet);
    return 1;
}
static inline int x5_relay_packet(const void *ptr,size_t bytes,unsigned index) {
    if(!ptr || bytes<X5_RELAY_SIZE || index>=X5_EDGE_N)return 0;
    const X5EdgeShape *s=&x5_edge_shapes[index];
    uint32_t packet[40];
    memcpy(packet,ptr,sizeof packet);
    if(packet[3] || packet[7])return 0;
    for(unsigned a=0;a<3;++a)
        if(packet[a]!=s->grid[a] || packet[4+a]!=s->local[a])return 0;
    for(unsigned m=0;m<8;m++){
        const uint32_t *out=packet+8+4*m;
        if(out[3]!=0x58350000u+m)return 0;
        for(unsigned a=0;a<3;a++){
            uint32_t n=s->grid[a],k=s->local[a];
            if(out[a]!=((m>>a)&1u?(uint32_t)(n%k!=0):n/k))return 0;
        }
    }
    return 1;
}
static inline int x5_relay_guards(const void *ptr,size_t bytes,unsigned index) {
    if(!ptr || bytes<X5_RELAY_OFFSET+X5_RELAY_SIZE || index>=X5_EDGE_N)return 0;
    const uint8_t *p=(const uint8_t *)ptr;
    if(!x5_relay_packet(p+X5_RELAY_OFFSET,X5_RELAY_SIZE,index))return 0;
    for(size_t i=X5_EDGE_BYTES;i<X5_RELAY_OFFSET;i++)if(p[i]!=0xa5)return 0;
    for(size_t i=X5_RELAY_OFFSET+X5_RELAY_SIZE;i<bytes;i++)if(p[i]!=0xa5)return 0;
    return 1;
}
static inline int x5_relay_match(const void *ptr,size_t bytes,unsigned index) {
    return x5_relay_guards(ptr,bytes,index) && x5_edge_match(ptr,X5_EDGE_BYTES,index);
}
// Select one whole uniform grid per packet. A standard Metal indirect
// dispatch obtains its group count from the buffer without a region origin.
enum { X5_UNIFORM_BYTES=X5_RELAY_OFFSET+X5_RELAY_SIZE+256 };
static inline int x5_uniform(unsigned index,X5EdgeShape *out,size_t *offset){
    static const unsigned record[X5_EDGE_N]={0,0,7,0,1,3};
    if(!out || !offset || index>=X5_EDGE_N)return 0;
    const X5EdgeShape *s=&x5_edge_shapes[index];
    const unsigned mask=record[index];
    X5EdgeShape part;
    for(unsigned a=0;a<3;a++){
        const unsigned n=s->grid[a],k=s->local[a];
        part.local[a]=(mask&(1u<<a))?n%k:k;
        part.grid[a]=(mask&(1u<<a))?n%k:n-n%k;
        if(!part.local[a] || !part.grid[a])return 0;
    }
    *out=part;
    *offset=X5_RELAY_OFFSET+32+16*mask;
    return 1;
}
