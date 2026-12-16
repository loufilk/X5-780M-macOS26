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
        uint64_t step=a.perImage?a.perImage:a.row*a.h;
        if(!step || step>(a.length-a.offset-1)/(a.d-1))return 0;
    }
    return 1;
}
