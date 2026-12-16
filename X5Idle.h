// SPDX-License-Identifier: MIT
#pragma once
#include <stdint.h>
#define X5_SEL_IDLE 123u
#define X5_IDLE_V1 UINT64_C(0x583549440001)
enum X5IdleField {
    X5_I_VERSION,X5_I_EPOCH,X5_I_SEQUENCE,X5_I_CMP,X5_I_GFX,
    X5_I_CMP_DONE,X5_I_GFX_DONE,X5_I_GRBM,X5_I_GRBM2,X5_I_CPF,X5_I_COUNT
};
enum { X5_I_INVALID=0,X5_I_PENDING=1,X5_I_BUSY=2,X5_I_IDLE=3 };
static inline unsigned x5_idle_class(const uint64_t *v,uint64_t epoch){
    if(!v || v[X5_I_VERSION]!=X5_IDLE_V1 || !epoch || v[X5_I_EPOCH]!=epoch ||
       v[X5_I_SEQUENCE]==UINT64_MAX || v[X5_I_CMP]>v[X5_I_SEQUENCE] ||
       v[X5_I_GFX]>v[X5_I_SEQUENCE] ||
       (v[X5_I_CMP]!=v[X5_I_SEQUENCE] && v[X5_I_GFX]!=v[X5_I_SEQUENCE]) ||
       v[X5_I_CMP_DONE]>v[X5_I_CMP] || v[X5_I_GFX_DONE]>v[X5_I_GFX] ||
       !v[X5_I_GRBM] || v[X5_I_GRBM]>=UINT32_MAX ||
       v[X5_I_GRBM2]>=UINT32_MAX || v[X5_I_CPF]>=UINT32_MAX)return X5_I_INVALID;
    if(v[X5_I_CMP_DONE]!=v[X5_I_CMP] || v[X5_I_GFX_DONE]!=v[X5_I_GFX])return X5_I_PENDING;
    // GFX11 GRBM CP_BUSY/GUI_ACTIVE, GRBM2 CPF_BUSY and CP_CPF_STATUS
    // POST_WPTR_GFX_BUSY, CPF_CMP_BUSY, CPC_CPF_BUSY and CPF_BUSY.
    return (v[X5_I_GRBM]&0xa0000000u) || (v[X5_I_GRBM2]&0x10000000u) ||
           (v[X5_I_CPF]&0xc8000001u) ? X5_I_BUSY:X5_I_IDLE;
}
#ifdef __cplusplus
namespace x5 {
struct IdleWindow {
    unsigned samples=0,pending=0,busy=0,idle=0,streak=0,longest=0;
    uint64_t first=0,last=0;
    bool add(const uint64_t *v,uint64_t epoch){
        const unsigned state=x5_idle_class(v,epoch);
        if(!state || samples>=16 || (samples && v[X5_I_SEQUENCE]<last))return false;
        if(!samples)first=v[X5_I_SEQUENCE];
        if(v[X5_I_SEQUENCE]!=last)streak=0;
        last=v[X5_I_SEQUENCE];++samples;
        if(state==X5_I_IDLE){++idle;++streak;if(longest<streak)longest=streak;}
        else {streak=0;if(state==X5_I_BUSY)++busy;else ++pending;}
        return true;
    }
};
}
#endif
