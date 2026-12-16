// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Phoenix CP configuration based on luuumi-dev/nullarc PR 14, 9f37791b,
// and the GFX11 register definitions. Values are byte offsets within the
// doorbell aperture. Indices in MES ADD_QUEUE remain dword offsets.
#pragma once
#include <stdint.h>
enum {
    X5_CP_BASE=0x1260, X5_CP_COUNT=6, X5_CP_MEC_FIRST=0, X5_CP_MEC_LAST=0x8a*8,
    X5_CP_GFX_FIRST=0x8b*8, X5_CP_GFX_LAST=0xff*8,
    X5_MES_USERS=0xff00, X5_MES_GFX_HQD=2, X5_MES_COMPUTE_HQD=12, X5_MES_SDMA_HQD=0xfc
};
typedef struct { uint32_t dword, value; } X5CpSetting;
static const X5CpSetting x5_cp[X5_CP_COUNT]={
    {X5_CP_BASE+0x1dfd,X5_CP_MEC_LAST}, {X5_CP_BASE+0x1dfc,X5_CP_MEC_FIRST},
    {X5_CP_BASE+0x1dfa,X5_CP_GFX_FIRST},{X5_CP_BASE+0x1dfb,X5_CP_GFX_LAST},
    {X5_CP_BASE+0x1e4e,7}, {X5_CP_BASE+0x1deb,1}
};
static inline int x5_cp_slot(uint32_t reg){
    for(unsigned i=0;i<X5_CP_COUNT;++i)if(reg==x5_cp[i].dword)return (int)i;
    return -1;
}
