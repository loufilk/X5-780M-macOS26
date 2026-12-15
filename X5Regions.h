#pragma once
#include "X5Layout.h"

// X5 v2. Offsets are relative to the firmware framebuffer, never CPU addresses.
// The allocator is a partition of the first 256 MiB. Do not grow the video pool
// into the second head or borrow the last 8 MiB even if the BAR is much larger.
#define X5_PLAN_VERSION 0x583503u
#define X5_SEL_VIDEO_WRITE 115u
#define X5_SEL_VIDEO_CLAIM 116u
#define X5_SEL_VIDEO_BOOT 117u
#define X5_VCN_STACK (196*X5_MIB)
#define X5_VCN_RING (X5_VCN_STACK+0xa1000ull)
#define X5_VIDEO_BEGIN (197*X5_MIB)
#define X5_VIDEO_MIN (32*X5_MIB)
#define X5_VIDEO_MAX (35*X5_MIB)
#define X5_EXT_BEGIN (232*X5_MIB)
#define X5_EXT_BYTES (16*X5_MIB)
#define X5_PAGE 4096ull
typedef struct { uint64_t offset,bytes; } X5Region;
typedef struct { X5Region micro,arena,second; uint64_t visible; } X5Plan;

static inline int x5_inside(X5Region r,uint64_t off,uint64_t bytes) {
    return bytes && r.bytes && r.offset<=UINT64_MAX-r.bytes && off>=r.offset &&
           bytes<=r.bytes && off-r.offset<=r.bytes-bytes;
}
static inline int x5_disjoint(X5Region a,X5Region b) {
    if (!a.bytes || !b.bytes) return 1;
    return a.offset<=b.offset ? b.offset-a.offset>=a.bytes : a.offset-b.offset>=b.bytes;
}
static inline int x5_plan(X5Layout l,X5Plan *out) {
    if (!out || !x5_valid(l)) return 0;
    const uint64_t end=l.size<l.window?l.size:l.window;
    const uint64_t visible=end<256*X5_MIB?end:256*X5_MIB;
    X5Plan p={{0,0},{0,0},{0,0},visible};
    if (visible>=X5_VIDEO_BEGIN+X5_VIDEO_MIN+8*X5_MIB) {
        p.micro.offset=X5_VCN_STACK; p.micro.bytes=X5_VCN_RING+X5_PAGE-X5_VCN_STACK;
        p.arena.offset=X5_VIDEO_BEGIN;
        uint64_t available=visible-X5_VIDEO_BEGIN-8*X5_MIB;
        p.arena.bytes=available<X5_VIDEO_MAX?available:X5_VIDEO_MAX;
    }
    if (visible>=X5_EXT_BEGIN+X5_EXT_BYTES+8*X5_MIB) {
        p.second.offset=X5_EXT_BEGIN; p.second.bytes=X5_EXT_BYTES;
    }
    const X5Region all[]={
        {0,16*X5_MIB},{X5_RING_OFF,0x10000},{20*X5_MIB,16*X5_MIB},
        {36*X5_MIB,28*X5_MIB},{X5_TOC_OFF,16*X5_MIB},{X5_TMR_OFF,X5_TMR_LEN},
        p.micro,p.arena,p.second};
    for(unsigned i=0;i<sizeof(all)/sizeof(all[0]);i++){
        if (all[i].offset>visible || all[i].bytes>visible-all[i].offset) return 0;
        for (unsigned j=0;j<i;j++) if (!x5_disjoint(all[i],all[j])) return 0;
    }
    *out=p;
    return 1;
}
static inline int x5_video_pool(X5Plan p,uint64_t off,uint64_t bytes) {
    return bytes>=X5_VIDEO_MIN && !((off|bytes)&(X5_PAGE-1)) && x5_inside(p.arena,off,bytes);
}
static inline int x5_video_write(X5Plan p,uint64_t off,uint64_t bytes) {
    const X5Region ring={X5_VCN_RING,X5_PAGE};
    return bytes && bytes<=1024 && !((off|bytes)&3) &&
        (x5_inside(p.arena,off,bytes) || (x5_inside(p.micro,off,bytes) && x5_inside(ring,off,bytes)));
}
static inline int x5_cpu_mapping(uint64_t bar,uint64_t window,X5Region r,uint64_t *addr) {
    if(!addr || !bar || (bar&4095) || bar>UINT64_MAX-window || !r.bytes ||
        r.offset>=window || r.bytes>window-r.offset) return 0;
    *addr=bar+r.offset;
    return 1;
}
