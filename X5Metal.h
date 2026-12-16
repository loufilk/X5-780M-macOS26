#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __OBJC__
typedef uint64_t * _Nullable X5AddressOutput;
@class NVMTLMeshInfo, NVMTLComputePipelineState;
typedef NVMTLMeshInfo * _Nonnull X5MeshInput;
typedef NVMTLComputePipelineState * _Nullable X5OptionalPipeline;
typedef const char * _Nonnull X5StageLabel;
#else
typedef uint64_t *X5AddressOutput;
#endif
static inline int x5_table_fits(size_t prefix,size_t count){
    return count && count<=SIZE_MAX/sizeof(uint64_t) && prefix<=SIZE_MAX/sizeof(uint64_t)-count;
}
static inline int x5_slots(size_t start,size_t length,size_t count){
    return start<=count && length<=count-start;
}
static inline int x5_buffer_address(uint64_t base,uint64_t length,uint64_t offset,X5AddressOutput out){
    if(!out || !base || offset>=length || offset>UINT64_MAX-base)return 0;
    *out=base+offset;return 1;
}
#ifdef __OBJC__
#import <Metal/Metal.h>
// Each slot can be empty. The caller must supply its array for a nonempty range.
typedef id<MTLBuffer> _Nullable X5BufferSlot;
typedef id<MTLFunctionHandle> _Nullable X5FunctionHandleSlot;
typedef id<MTLVisibleFunctionTable> _Nullable X5VisibleFunctionTableSlot;
typedef id<MTLIntersectionFunctionTable> _Nullable X5IntersectionFunctionTableSlot;
#endif

static inline int x5_scissor(uint64_t x,uint64_t y,uint64_t w,uint64_t h){
    return x<=INT32_MAX && y<=INT32_MAX && w<=INT32_MAX-x && h<=INT32_MAX-y;
}

// Preflight a Metal texture/buffer copy before narrowing arguments or
// publishing a dirty surface. The per-format pitch check runs in the encoder.
typedef struct {
    uint64_t x,y,z,w,h,d;
    uint64_t level,baseLevel,slice,baseSlice,depth;
    uint64_t offset,row,perImage,length;
    int volume;
} X5Blit;
static inline int x5_blit_shape(X5Blit a){
    if(!a.w || !a.h || !a.d || a.x>INT32_MAX || a.y>INT32_MAX ||
       a.w>UINT32_MAX-a.x || a.h>UINT32_MAX-a.y ||
       a.level>=32 || a.baseLevel>=32-a.level || a.row>UINT32_MAX ||
       a.offset>=a.length)return 0;
    if(a.volume){
        uint64_t limit=a.depth>>a.level;
        if(!limit)limit=1;
        if(!a.depth || a.slice || a.z>INT32_MAX || a.z>=limit ||
           a.d>limit-a.z || a.d-1>INT32_MAX-a.z)return 0;
    }else if(a.z || a.d!=1 || a.slice>UINT32_MAX || a.baseSlice>UINT32_MAX-a.slice)return 0;
    if(a.d>1){
        // This is only a lower bound. The actual block height is known to the encoder.
        uint64_t step=a.perImage?a.perImage:a.row;
        if(!step || step>(a.length-a.offset-1)/(a.d-1))return 0;
    }
    return 1;
}

// A nonempty region is expressed in texels. For a compressed format Vulkan
// allows a partial block only where the copied region reaches an image edge.
typedef struct {
    uint32_t iw,ih,layers,level,layer,x,y,w,h,bw,bh,bpp,row;
    uint64_t offset,bytes;
    int volume;
} X5Copy;
static inline uint32_t x5_level(uint32_t v,uint32_t level){
    return level<32 && (v>>level)?v>>level:1;
}
static inline uint32_t x5_row_texels(X5Copy a){
    if(!a.iw || !a.ih || !a.w || !a.h || !a.bw || !a.bh || !a.bpp || a.level>=32 ||
       a.x>INT32_MAX || a.y>INT32_MAX || a.offset>a.bytes)return 0;
    uint32_t depth=a.layers?a.layers:1;
    if(a.volume){
        if(a.layer>=x5_level(depth,a.level) || a.layer>INT32_MAX)return 0;
    }else if(a.layer>=depth)return 0;
    uint32_t iw=x5_level(a.iw,a.level),ih=x5_level(a.ih,a.level);
    if(a.x>=iw || a.y>=ih || a.w>iw-a.x || a.h>ih-a.y ||
       a.x%a.bw || a.y%a.bh || (a.w%a.bw && a.w!=iw-a.x) || (a.h%a.bh && a.h!=ih-a.y))return 0;
    uint64_t cols=1+(a.w-1)/a.bw,rows=1+(a.h-1)/a.bh,tight=cols*a.bpp;
    uint64_t stride=a.row?a.row:tight;
    if(stride<tight || stride>INT32_MAX || stride%a.bpp || tight>a.bytes-a.offset ||
       rows-1>(a.bytes-a.offset-tight)/stride)return 0;
    uint64_t width=stride/a.bpp*a.bw;
    return width<=UINT32_MAX?(uint32_t)width:0;
}

// Validate at the original NSUInteger width before the translator can truncate the grid.
static inline int x5_dispatch_axis(uint64_t count,uint64_t local,int isGroups){
    return local && local<=UINT32_MAX && count &&
           count<=(isGroups?UINT32_MAX/local:UINT32_MAX);
}
static inline int x5_indirect_args(uint64_t bytes,uint64_t offset){
    return !(offset&3) && offset<=bytes && bytes-offset>=3*sizeof(uint32_t);
}

// Validate a complete slice range before any barrier or encoder side effect.
// Columns and rows count format blocks. The final row need not include padding.
typedef struct { uint64_t spacing,end; uint32_t rowTexels; } X5CopyPlan;
#ifdef __OBJC__
typedef X5CopyPlan * _Nullable X5PlanOutput;
#else
typedef X5CopyPlan *X5PlanOutput;
#endif
static inline int x5_copy_plan(X5Copy a,uint64_t slices,uint64_t perImage,
                               uint32_t alignment,X5PlanOutput out){
    uint32_t texels=x5_row_texels(a);
    if(!out || !texels || !alignment || a.offset%alignment || !slices ||
       (!a.volume && slices!=1))return 0;
    if(a.volume && (slices>x5_level(a.layers,a.level)-a.layer ||
       slices-1>INT32_MAX-a.layer))return 0;
    uint64_t rows=1+(a.h-1)/a.bh;
    uint64_t stride=(uint64_t)(texels/a.bw)*a.bpp;
    uint64_t tight=(uint64_t)(1+(a.w-1)/a.bw)*a.bpp;
    // x5_row_texels established stride <= INT32_MAX and at least one full slice.
    uint64_t active=(rows-1)*stride+tight,spacing=perImage?perImage:rows*stride;
    if(slices>1 && (spacing<active || spacing%alignment ||
       slices-1>(a.bytes-a.offset-active)/spacing))return 0;
    X5CopyPlan result={spacing,a.offset+(slices-1)*spacing+active,texels};
    *out=result;
    return 1;
}
