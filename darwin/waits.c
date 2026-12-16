// SPDX-License-Identifier: MIT
#include "ac_darwin_kext.h"
#include <errno.h>
#include <assert.h>
#include <stdio.h>
int acd_mock_open(struct acd_kext **p){(void)p;return -ENODEV;}
int acd_kext_open_iokit(struct acd_kext **p){(void)p;return -ENODEV;}
int main(void){
    struct drm_amdgpu_cs_chunk_ib ib={.ib_bytes=32};
    struct drm_amdgpu_cs_chunk_syncobj records[4096];
    for(unsigned i=0;i<4096;i++)records[i]=(struct drm_amdgpu_cs_chunk_syncobj){.handle=i+1,.point=(1ull<<40)+i};
    struct drm_amdgpu_cs_chunk a={AMDGPU_CHUNK_ID_IB,sizeof(ib)/4,(uintptr_t)&ib};
    struct drm_amdgpu_cs_chunk b={AMDGPU_CHUNK_ID_SYNCOBJ_TIMELINE_WAIT,sizeof(records)/4,(uintptr_t)records};
    const uint64_t list[]={(uintptr_t)&a,(uintptr_t)&b,(uintptr_t)&b};
    struct acd_cs_plan p;
    assert(!acd_cs_plan_init(&p,1,0,3,list) && p.n_waits==8192);
    for(unsigned i=0;i<8192;i++)assert(p.waits[i].handle==i%4096+1 && p.waits[i].point==records[i%4096].point);
    acd_cs_plan_fini(&p);
    b.length_dw--;assert(acd_cs_plan_init(&p,1,0,2,list)==-EINVAL);
    b.chunk_data=0;b.length_dw=4;assert(acd_cs_plan_init(&p,1,0,2,list)==-EINVAL);
    a.length_dw+=1u<<30;assert(acd_cs_plan_init(&p,1,0,1,list)==-EINVAL);
    assert(acd_cs_plan_init(&p,1,0,1,NULL)==-EINVAL);
    puts("8192 timeline records checked");
}
