// SPDX-License-Identifier: MIT
#include "ac_darwin_kext.h"
#include <errno.h>
#include <assert.h>
#include <stdio.h>
int acd_mock_open(struct acd_kext **p){(void)p;return -ENODEV;}
int acd_kext_open_iokit(struct acd_kext **p){(void)p;return -ENODEV;}
static uint64_t status[3];
static int reply(void *ctx,uint32_t sel,const uint64_t *si,uint32_t n,const void *in,size_t bytes,
    uint64_t *so,uint32_t *no,void *out,size_t *os){
    assert(sel==ACD_SEL_WAIT_SEQ && *no==3);
    for(unsigned i=0;i<3;i++)so[i]=status[i];
    return 0;
}
static void sequences(void){
    struct acd_kext_ops ops={.call=reply};
    struct acd_kext *k=acd_kext_create(&ops,NULL);
    assert(k);
    unsigned tried=0;
    for(unsigned i=0;i<=9;i++)for(unsigned j=0;j<=9;j++)for(unsigned b=0;b<3;b++)
        for(unsigned q=0;q<=10;q++){
            bool busy=false;
            status[0]=b;status[1]=i;status[2]=j;
            uint64_t target=q==10?N48N_SEQ_LAST:q;
            unsigned effective=q==10?j:q;
            bool expected=b<2 && i<=j && effective<=j && b==(i<effective);
            struct acd_wait_status st={.retired=100,.emitted=100};
            int r=acd_kext_wait_seq(k,target,0,&busy,&st);
            if(expected)assert(!r && busy==!!b && st.retired==i && st.emitted==j);
            else assert(r==-EIO && st.retired==100 && st.emitted==100 && !busy);
            tried++;
        }
    for(unsigned i=0;i<2;i++){
        bool busy=true;
        struct acd_wait_status out={.retired=100,.emitted=100};
        status[0]=i;status[1]=i?9:N48N_SEQ_LAST;status[2]=N48N_SEQ_LAST;
        assert(acd_kext_wait_seq(k,N48N_SEQ_LAST,0,&busy,&out)==-EIO);
        assert(out.emitted==100 && out.retired==100 && busy);
    }
    puts("Wait-last kept the query-only sentinel out of completion data");
    acd_kext_destroy(k);
    printf("%u sequence replies checked\n",tried);
}
int main(void){
    sequences();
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
