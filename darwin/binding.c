// SPDX-License-Identifier: MIT
#include "ac_darwin_kext.h"
#include "X5Progress.h"
#include "X5Binding.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

static uint64_t data[]={X5_BIND_V1,1001,1004,3,0x19001002,0x50081d05,0xba,12,13,3,3};
static uint64_t state[]={X5_PROGRESS_V1,3,0,0,0,0,3,1};
static unsigned count=X5_BIND_LEN,calls;
static int call(void *opaque,uint32_t sel,const uint64_t *si,uint32_t ns,const void *in,size_t bytes,
                uint64_t *so,uint32_t *nout,void *out,size_t *os){
    assert(ns==1 && !bytes && !in && so && !out);
    ++calls;
    if(sel==X5_SEL_BINDING){
        assert(*si==X5_BIND_V1 && *nout==X5_BIND_LEN);
        *nout=count;memcpy(so,data,sizeof data);
    }else{
        assert(sel==X5_SEL_PROGRESS && *si==X5_PROGRESS_V1 && *nout==X5_PROGRESS_LEN);
        memcpy(so,state,sizeof state);
    }
    return 0;
}
static const struct acd_kext_ops ops={.call=call};
int acd_mock_open(struct acd_kext **p){(void)p;return -ENODEV;}
int acd_kext_open_iokit(struct acd_kext **p){*p=acd_kext_create(&ops,NULL);return *p?0:-ENOMEM;}
int main(void){
    struct phx_topology p={.version=1,.flags=3,.vendor=0x1002,.device=0x1900,.revision=0xba,
       .subvendor=0x1d05,.subdevice=0x5008,.num_shader_engines=1,.num_shader_arrays_per_engine=2,
       .num_cu_per_sh=6,.num_rb_pipes=4,.enabled_rb_pipes_mask=13,.cu_active_number=12,.cu_bitmap={{63,63}}};
    uint64_t v[X5_BIND_LEN]={0};
    struct acd_kext *k=acd_kext_create(&ops,NULL);
    assert(!acd_kext_x5_live(k) && acd_kext_x5_pin(k,&p) && acd_kext_x5_binding(k,v) && !calls);
    acd_kext_destroy(k);
    assert(!acd_kext_open(&k) && acd_kext_x5_live(k));
    assert(acd_kext_x5_binding(k,v) && !calls);
    count=10;assert(acd_kext_x5_pin(k,&p)==-EPROTO);
    count=12;assert(acd_kext_x5_pin(k,&p)==-EPROTO);
    count=11;state[1]++;assert(acd_kext_x5_pin(k,&p)==-EPROTO);state[1]--;
    state[2]=state[4]=1;assert(acd_kext_x5_pin(k,&p)==-EPROTO);state[2]=state[4]=0;
    p.enabled_rb_pipes_mask=15;assert(acd_kext_x5_pin(k,&p)==-EPROTO);p.enabled_rb_pipes_mask=13;
    assert(!acd_kext_x5_pin(k,&p) && acd_kext_x5_pin(k,&p)==-EINVAL);
    for(int i=0;i<X5_BIND_LEN;i++){
        data[i]^=1;assert(acd_kext_x5_binding(k,v)==-EPROTO);data[i]^=1;
        for(int j=0;j<X5_BIND_LEN;j++)assert(!v[j]);
    }
    state[1]++;assert(acd_kext_x5_progress(k,v)==-EPROTO);state[1]--;
    assert(!acd_kext_x5_binding(k,v) && !memcmp(v,data,sizeof data));
    acd_kext_destroy(k);
    puts("Mesa binding pin refused changed identities, stale epochs and non-live backends");
}
