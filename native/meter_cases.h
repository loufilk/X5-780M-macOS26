// SPDX-License-Identifier: MIT
#include "X5Provider.h"
typedef int (*X5Snapshot)(VkDevice,uint64_t *,uint32_t);
static X5Snapshot x5Snapshot,x5Binding;
static uint64_t x5Pinned[X5_BIND_LEN],x5Session;
#include "Meter.inc"
static unsigned meterFault;
static int identity_source(VkDevice dev,uint64_t *v,uint32_t count){
    assert(dev==g_dev && count==X5_BIND_LEN);
    memcpy(v,x5Pinned,sizeof x5Pinned);
    if(meterFault<X5_BIND_LEN)v[meterFault]^=1;
    return meterFault==11?-1:0;
}
static int progress_source(VkDevice dev,uint64_t *v,uint32_t count){
    assert(dev==g_dev && count==X5_PROGRESS_LEN);
    const uint64_t p[]={X5_PROGRESS_V1,9,101,101,4,0,3,1};
    memcpy(v,p,sizeof p);
    if(meterFault==12)v[X5_P_EPOCH]++;
    if(meterFault==13)v[X5_P_LIVE]=0;
    if(meterFault==14)g_state=-1;
    return meterFault==15?-1:0;
}
static void meter_cases(void){
    const VkDevice original=g_dev;
    int state=g_state;
    const uint64_t good[]={X5_BIND_V1,1001,1004,9,0x19001002,0x50081d05,0xba,12,13,3,3};
    memcpy(x5Pinned,good,sizeof good);x5Session=9;
    x5Binding=identity_source;x5Snapshot=progress_source;g_dev=(VkDevice)&g_dev;
    uint64_t binding[X5_BIND_LEN],p[X5_PROGRESS_LEN];
    for(meterFault=0;meterFault<=17;meterFault++){
        g_state=meterFault==16?-1:1;
        memset(binding,0x5a,sizeof binding);memset(p,0x5a,sizeof p);
        int available=meterFault>=12 && meterFault!=16;
        assert((x5_metal_binding_v1(binding,X5_BIND_LEN)==0)==available);
        assert((x5_metal_progress_v1(p,X5_PROGRESS_LEN)==0)==(meterFault==17));
        if(!available)for(unsigned i=0;i<X5_BIND_LEN;i++)assert(!binding[i]);
        if(meterFault!=17)for(unsigned i=0;i<X5_PROGRESS_LEN;i++)assert(!p[i]);
    }
    assert(x5_binding_same(binding,good) && x5_progress_valid(p));
    assert(x5_metal_binding_v1(NULL,X5_BIND_LEN) && x5_metal_binding_v1(p,X5_PROGRESS_LEN));
    assert(x5_metal_progress_v1(NULL,X5_PROGRESS_LEN) && x5_metal_progress_v1(binding,X5_BIND_LEN));
    g_state=state;g_dev=original;
    puts("Metal meter validated 18 live-state cases and 4 invalid calls");
}
