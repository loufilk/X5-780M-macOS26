// SPDX-License-Identifier: MIT
#include "ac_darwin_kext.h"
#include <errno.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
int acd_mock_open(struct acd_kext **p){(void)p;return -ENODEV;}
int acd_kext_open_iokit(struct acd_kext **p){(void)p;return -ENODEV;}
static unsigned calls,used,target;
static int record(void *ctx,uint32_t sel,const uint64_t *si,uint32_t n,const void *in,size_t bytes,
    uint64_t *so,uint32_t *no,void *out,size_t *os){
    struct n48n_cs_in hdr;
    assert(sel==ACD_SEL_SUBMIT && !n && *no==1 && bytes>=sizeof hdr);
    memcpy(&hdr,in,sizeof hdr);
    assert(hdr.num_ibs && hdr.num_ibs<=64 && bytes==sizeof hdr+sizeof(struct n48n_cs_ib)*hdr.num_ibs);
    used+=hdr.num_ibs;
    assert(used<=target && !!(hdr.flags&N48N_CS_HAS_FENCE)==(target==used));
    so[0]=++calls;
    return 0;
}
int main(void){
    struct acd_kext_ops ops={.call=record};
    struct acd_kext *k=acd_kext_create(&ops,NULL);
    struct n48n_cs_ib ib[257]={0};
    struct acd_cs_plan p={.ibs=ib,.has_fence=true,.fence_handle=5,.ctx_id=1};
    assert(k);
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
    acd_kext_destroy(k);
    puts("257 split sizes and 256 mixed-engine refusals checked");
}
