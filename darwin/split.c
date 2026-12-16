// SPDX-License-Identifier: MIT
#include "ac_darwin_kext.h"
#include <errno.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
int acd_mock_open(struct acd_kext **p){(void)p;return -ENODEV;}
int acd_kext_open_iokit(struct acd_kext **p){(void)p;return -ENODEV;}
static unsigned calls,used,target,trigger,mode;
static int record(void *ctx,uint32_t sel,const uint64_t *si,uint32_t n,const void *in,size_t bytes,
    uint64_t *so,uint32_t *no,void *out,size_t *os){
    struct n48n_cs_in hdr;
    assert(sel==ACD_SEL_SUBMIT && !n && *no==1 && bytes>=sizeof hdr);
    memcpy(&hdr,in,sizeof hdr);
    assert(hdr.num_ibs && hdr.num_ibs<=64 && bytes==sizeof hdr+sizeof(struct n48n_cs_ib)*hdr.num_ibs);
    used+=hdr.num_ibs;
    assert(used<=target && !!(hdr.flags&N48N_CS_HAS_FENCE)==(target==used));
    so[0]=++calls;
    if(trigger==calls){
        if(mode==1)return ACD_KR_NO_MEMORY;
        if(mode==2)*no=0;
        if(mode==3)so[0]=0;
        if(mode==4)so[0]=calls-1;
        if(mode==5)so[0]=N48N_SEQ_LAST;
    }
    return 0;
}
static void plans(void){
    struct drm_amdgpu_cs_chunk_ib ib={.ib_bytes=32,.va_start=0x10000};
    struct drm_amdgpu_cs_chunk a={.chunk_id=AMDGPU_CHUNK_ID_IB,.length_dw=sizeof(ib)/4,.chunk_data=(uintptr_t)&ib};
    struct drm_amdgpu_cs_chunk b={0};
    uint64_t chunks[]={(uintptr_t)&a,(uintptr_t)&b};
    struct acd_cs_plan p;
    const uint32_t dependency[]={AMDGPU_CHUNK_ID_DEPENDENCIES,AMDGPU_CHUNK_ID_SCHEDULED_DEPENDENCIES};
    for(unsigned i=0;i<2;++i){
        b.chunk_id=dependency[i];b.length_dw=0;
        assert(!acd_cs_plan_init(&p,1,0,2,chunks));
        acd_cs_plan_fini(&p);
        b.length_dw=1;b.chunk_data=(uintptr_t)&a;
        assert(acd_cs_plan_init(&p,1,0,2,chunks)==-EINVAL && !p.ibs);
    }
    for(unsigned i=0;i<3;++i){
        ib.ring=(i==0);ib.ip_instance=(i==1);ib.ip_type=i==2?2:0;
        assert(acd_cs_plan_init(&p,1,0,1,chunks)==-EINVAL && !p.ibs);
    }
}
int main(void){
    plans();
    struct acd_kext_ops ops={.call=record};
    struct acd_kext *k=acd_kext_create(&ops,NULL);
    struct n48n_cs_ib ib[257]={0};
    struct acd_cs_plan p={.ibs=ib,.has_fence=true,.fence_handle=5,.ctx_id=1};
    assert(k);
    for(unsigned j=0;j<257;j++){
        ib[j].va_start=(j&1?0xffff800000000000ull:0)+0x10000+4096*j;
        ib[j].ib_bytes=32;
        ib[j].flags=(j%8)<<1;
    }
    for(target=1;target<=257;target++){
        p.n_ibs=target;calls=used=0;
        uint64_t seq=0;
        if(target>1){
            ib[target-1].ip_type=1;
            assert(acd_kext_submit(k,&p,&seq)==-EINVAL && !calls);
            ib[target-1].ip_type=0;
        }
        assert(!acd_kext_submit(k,&p,&seq) && used==target && calls==(target+63)/64 && seq==calls);
    }
    target=p.n_ibs=257;
    calls=used=0;
    unsigned bad=0;
    for(unsigned j=0;j<257;j++){
        struct n48n_cs_ib saved=ib[j];
        for(unsigned kcase=0;kcase<12;kcase++){
            switch(kcase){
            case 0:ib[j].va_start=0x1000;break;
            case 1:ib[j].va_start=0x800000000000ull;break;
            case 2:ib[j].va_start|=2;break;
            case 3:ib[j].va_start=0x7ffffffffffcull;break;
            case 4:ib[j].va_start=0xfffffffffffffffcull;break;
            case 5:ib[j].ib_bytes=0;break;
            case 6:ib[j].ib_bytes=2;break;
            case 7:ib[j].ib_bytes=0x400000;break;
            case 8:ib[j]._pad=1;break;
            case 9:ib[j].flags=AMDGPU_IB_FLAGS_SECURE;break;
            case 10:ib[j].ip_instance=1;break;
            case 11:ib[j].ring=1;break;
            }
            uint64_t seq=91;
            assert(acd_kext_submit(k,&p,&seq)==-EINVAL && !calls && seq==91);
            ++bad;
            ib[j]=saved;
        }
    }
    for(unsigned i=0;i<5;++i){
        struct acd_cs_plan invalid=p;
        if(i==0)invalid.ctx_id=0;
        if(i==1)invalid.ctx_id=N48N_MAX_CTX+1;
        if(i==2)invalid.fence_handle=0;
        if(i==3)invalid.fence_handle=N48N_MAX_BOS;
        if(i==4)invalid.fence_offset=4;
        uint64_t seq=91;
        assert(acd_kext_submit(k,&invalid,&seq)==-EINVAL && !calls && seq==91);
        ++bad;
    }
    assert(bad==3089);
    puts("3089 invalid plans stopped before the first split");
    for(mode=1;mode<=5;mode++)for(trigger=1;trigger<=5;trigger++){
        calls=used=0;
        uint64_t seq=0xdeadbeef;
        int err=acd_kext_submit(k,&p,&seq);
        assert(err==((mode==1 && trigger==1)?-ENOMEM:-ECANCELED));
        assert(calls==trigger && seq==0xdeadbeef);
    }
    puts("25 split interruption and malformed ACK cases rejected");
    acd_kext_destroy(k);
    puts("257 split sizes and 256 mixed-engine refusals checked");
}
