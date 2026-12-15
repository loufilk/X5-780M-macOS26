#pragma once
#include <stdint.h>
#include <stddef.h>
static inline size_t x5_surface_span(uintptr_t base,size_t alloc,size_t align,size_t page,
                                    size_t row,size_t height,size_t pixelBytes){
    if(!base || !alloc || !page || !align || (page&(page-1)) || (align&(align-1)) ||
       (base&(align-1)) || (base&(page-1)) || !height || !pixelBytes ||
       row%32 || pixelBytes>row || pixelBytes>alloc || height-1>(alloc-pixelBytes)/row ||
       alloc>SIZE_MAX-(page-1))return 0;
    size_t span=(alloc+page-1)&~(page-1);
    return !(span&(align-1)) && span<=UINTPTR_MAX-base?span:0;
}
static inline int x5_promote_surface(size_t planes,int unknown,int framebufferOnly){
    return planes<=1 && unknown && !framebufferOnly;
}
