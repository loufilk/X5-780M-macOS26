#pragma once
#include "X5Layout.h"
// VMID0 flat table ends here. Reserve two different, zeroed local pages before KIQ.
#define X5_GART_VA UINT64_C(0x7fff00000000)
#define X5_GART_PT 0x2400000ull
#define X5_GART_ENTRIES 32768u
#define X5_GART_SCRATCH (X5_GART_PT+X5_GART_ENTRIES*8ull)
#define X5_GART_FAULT (X5_GART_SCRATCH+4096)
typedef struct {uint32_t low,high;uint64_t scratch,fault;} X5Aperture;
static inline int x5_aperture(X5Layout l,X5Aperture *out){
    if(!out || !x5_valid(l) || X5_GART_FAULT+4096>0x2500000ull ||
       X5_GART_FAULT+4096>l.window || X5_GART_ENTRIES*4096ull>l.size)return 0;
    // Distinguish direct MC access from a translated VMID0 address.
    if(l.mc<X5_GART_VA+X5_GART_ENTRIES*4096ull && X5_GART_VA<l.mc+l.size)return 0;
    out->low=(uint32_t)(l.mc>>18);
    out->high=(uint32_t)((l.mc+l.size-1)>>18);
    out->scratch=(l.phys+X5_GART_SCRATCH)>>12;
    out->fault=(l.phys+X5_GART_FAULT)>>12;
    return 1;
}
