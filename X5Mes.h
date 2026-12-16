#pragma once
#include "X5Layout.h"
#include "X5Gart.h"
#define X5_SEL_MES 119u
#define X5_SEL_MES_DATA 120u
#define X5_MES_MAX_BYTES 1024u
static inline int x5_mes_region(uint64_t off,uint64_t length,unsigned adopted){
    if(!length || length>X5_MES_MAX_BYTES || ((off|length)&3) || adopted>1)return 0;
    if(x5_span(0x2570000,0x7000,off,length) || x5_span(0x2520040,4,off,length) ||
       x5_span(0x2510000,0x4000,off,length))return 1;
    if(adopted)return 0;
    return x5_span(X5_GART_PT,X5_GART_FAULT+4096-X5_GART_PT,off,length) ||
           x5_span(0x2500000,0x4000,off,length) || x5_span(0x2520000,16,off,length) ||
           x5_span(0x2540000,0x4000,off,length);
}
#define X5_MES_V1 UINT64_C(0x58354d450001)
#define X5_MES_WORDS 6u
enum X5MesState { X5_IDLE=0,X5_RESERVED=1,X5_COMPLETE=2,X5_INTERRUPTED=3 };
static inline int x5_mes_state(const uint64_t *v,uint64_t epoch,uint32_t phase,unsigned queues){
    return v && v[0]==X5_MES_V1 && v[1] && (!epoch || v[1]==epoch) &&
        v[2]==1 && v[3]==queues && queues<4 && v[4]==1 && v[5]==phase;
}
#define X5_MES_FRAME_DW 64u
#define X5_MES_RING_DW 1024u
static inline int x5_mes_room(uint32_t wptr,uint64_t seq,uint64_t bytes,uint64_t offset){
    return bytes==4*X5_MES_FRAME_DW && !(offset&3) && offset<=bytes-16 &&
           wptr<=X5_MES_RING_DW-2*X5_MES_FRAME_DW && !(wptr%(2*X5_MES_FRAME_DW)) &&
           seq==wptr/(2*X5_MES_FRAME_DW);
}
static inline int x5_mes_done(uint64_t want,uint64_t observed,uint64_t status){
    return want && observed==want && status==1;
}
