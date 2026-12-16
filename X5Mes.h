#pragma once
#include "X5Layout.h"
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
