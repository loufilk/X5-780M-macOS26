// SPDX-License-Identifier: MIT
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include "ac_darwin_drm.h"
#include "ac_darwin_kext.h"
#include "util/u_sync_provider.h"
struct state {unsigned calls; uint64_t expected; int err;};
static int poll_seq(void *ctx,uint64_t seq,uint64_t rel,bool *busy,uint64_t *done){
    struct state *s=ctx;
    assert(seq==s->expected && rel<=20000000);
    ++s->calls;
    *busy=s->calls==1;
    *done=*busy?seq-1:seq;
    return s->err;
}
static void batch(void){
    struct util_sync_provider *p=acd_sync_provider_create(NULL);
    assert(p);
    uint32_t x,y;
    assert(!p->create(p,0,&x) && !p->create(p,0,&y));
    struct acd_cs_sync a[66]={{.handle=x}};
    for(unsigned i=1;i<66;i++)a[i]=(struct acd_cs_sync){.handle=y,.point=i,.timeline=true};
    a[65].handle=0;
    assert(acd_sync_cs_batch(p,a,66,20,0)==-EINVAL);
    assert(acd_sync_cs_wait_ready(p,x,0,0,0)==-ETIME);
    assert(acd_sync_cs_wait_ready(p,y,1,0,0)==-ETIME);
    a[65].handle=y;
    assert(!acd_sync_cs_batch(p,a,66,0,0));
    assert(acd_sync_cs_wait_ready(p,y,65,0,0)==-ETIME);
    assert(!acd_sync_cs_batch(p,a,66,20,0));
    for(unsigned i=1;i<66;i++)assert(!acd_sync_cs_wait_ready(p,y,i,0,0));
    assert(!acd_sync_cs_wait_ready(p,x,0,0,0));
    assert(acd_sync_cs_wait_ready(p,x,0,100000000,1)==-ENODEV);
    p->finalize(p);
}
int main(void){
    batch();
    for(unsigned producer=0;producer<2;producer++)for(unsigned bin=0;bin<2;bin++){
        struct state s={0,47,0};
        const struct acd_sync_backend be={.wait_seq=poll_seq,.ctx=&s};
        struct util_sync_provider *p=acd_sync_provider_create(&be);
        assert(p);
        uint32_t x=0,y=0;
        assert(!p->create(p,0,&x) && !p->create(p,0,&y));
        uint64_t point=bin?0:19,other=bin?53:0;
        assert(!acd_sync_cs_attach(p,x,point,47,producer));
        assert(!acd_sync_cs_wait_ready(p,x,point,0,producer) && !s.calls);
        assert(!p->transfer(p,y,other,x,point,0));
        assert(!acd_sync_cs_wait_ready(p,y,other,0,producer) && !s.calls);
        assert(acd_sync_cs_wait_ready(p,y,other,0,1-producer)==-ETIME && !s.calls);
        assert(!acd_sync_cs_wait_ready(p,y,other,1000000000,1-producer) && s.calls==2);
        assert(!acd_sync_cs_wait_ready(p,x,point,0,1-producer) && s.calls==2);
        s.expected=48;s.err=-ETIME;
        assert(!acd_sync_cs_attach(p,y,other+1,48,producer));
        assert(acd_sync_cs_wait_ready(p,y,other+1,1000000000,1-producer)==-ECANCELED);
        assert(acd_sync_cs_attach(p,y,other+2,0,producer)==-EINVAL);
        assert(acd_sync_cs_attach(p,y,other+2,50,2)==-EINVAL);
        assert(!p->destroy(p,x) && !p->destroy(p,y));
        p->finalize(p);
    }
    puts("Both inter-engine directions and both payload types passed");
}
