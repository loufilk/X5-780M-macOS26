// SPDX-License-Identifier: MIT
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include "X5Binding.h"
#include "X5Surface.h"
typedef unsigned io_connect_t,io_service_t;
enum {kIOMainPortDefault=0,KERN_SUCCESS=0};
static unsigned g_dev=1,fail,services,active,marks,opens;
static int bit=-1;
static _Atomic int g_state=1;
static uint32_t (*pnvk_surface_dirty)(unsigned,uint32_t,uint32_t);
static const uint64_t pinned[]={X5_BIND_V1,UINT64_C(0x12345678abcdef01),1004,UINT64_C(0x100000002),0x19001002,0x50081d05,0xba,12,13,3,3};
static int x5_metal_binding_v1(uint64_t *a,unsigned n){
    assert(n==X5_BIND_LEN && sizeof pinned==8*n);
    memcpy(a,pinned,sizeof pinned);
    return fail==1;
}
static unsigned IOServiceMatching(const char *s){assert(!strcmp(s,"PhxBringup"));return 8;}
static unsigned IOServiceGetMatchingService(unsigned p,unsigned t){
    assert(!p && t==8 && !services);
    if(fail==2)return 0;
    ++services;return 7;
}
static unsigned IORegistryEntryGetRegistryEntryID(unsigned s,uint64_t *id){
    assert(s==7 && services==1);
    *id=pinned[X5_B_SERVICE]+(fail==4);
    return fail==3;
}
static unsigned mach_task_self(void){return 9;}
static unsigned IOServiceOpen(unsigned s,unsigned t,uint32_t kind,unsigned *c){
    assert(services==1 && s==7 && t==9 && kind==0x4e34384e && !active);
    if(fail==5 || fail==6)return fail==5;
    ++opens;++active;*c=12;return 0;
}
static void IOObjectRelease(unsigned s){assert(s==7 && services==1);--services;}
static void IOServiceClose(unsigned c){assert(active==1 && c==12);--active;}
static int IOConnectCallScalarMethod(unsigned c,unsigned sel,const uint64_t *in,unsigned n,uint64_t *out,uint32_t *m){
    assert(c==12 && active==1);
    if(sel==0){
        assert(n==2 && in[0]==1 && in[1]==256 && *m==4 && services);
        const uint64_t data[]={(12u<<16)|1u,34,64,8};
        memcpy(out,data,sizeof data);
        if(fail==8)*m=3;
        if(fail>=9 && fail<=12)out[fail-9]^=1;
        return fail==7;
    }
    if(sel==X5_SEL_BINDING){
        assert(n==1 && *in==X5_BIND_V1 && *m==X5_BIND_LEN && services);
        memcpy(out,pinned,sizeof pinned);
        if(fail==14)--*m;
        if(fail==15)atomic_store(&g_state,-1);
        if(fail==16)out[X5_B_EPOCH]=0;
        if(bit>=0)out[bit/64]^=UINT64_C(1)<<(bit%64);
        return fail==13;
    }
    assert(sel==22 && !services && *m==1 && n==2 && in[1]<2 && (in[0] || !in[1]));
    ++marks;
#ifdef X5_MARK_CHAIN
    extern int x5_route(uint64_t *,uint64_t *);
    uint64_t copy[]={in[0],in[1]};
    return x5_route(copy,out);
#endif
    *out=fail==18?(UINT64_C(1)<<32):fail==19?0x80000002u:0;
    if(fail==17)*m=0;
    return fail==20;
}
#include "MarkLink.inc"
static unsigned attempts,denied;
static uint32_t reply(uint32_t sid,int pending){
    assert(sid==51 && (pending==0 || pending==1));
    return ++attempts<=denied?0x80000007:0;
}
static void policy(void){
    assert(!x5_surface_notify(NULL,51,1) && !x5_surface_notify(reply,0,0) && !x5_surface_notify(reply,51,2));
    for(denied=0;denied<=2;denied++)for(int pending=0;pending<=1;pending++){
        attempts=0;
        const int pass=x5_surface_notify(reply,51,pending);
        assert(pass==(denied<(pending?1u:2u)) && attempts==(pending || !denied?1u:2u));
    }
    unsigned checked=0;
    for(unsigned n=0;n<=64;n++)for(unsigned yes=0;yes<=n+1;yes++){
        const int ack=x5_surface_acknowledged(n,yes);
        for(unsigned f=0;f<8;f++){
            const int wait=x5_surface_must_wait(f&1,f&2,f&4,ack);
            assert(wait==((f&1) && (f&6) && (!n || n!=yes)));
            ++checked;
        }
    }
    assert(checked==17680);
    puts("17680 compositor wait decisions and six bounded notification retries");
}
int main(void){
    policy();
    for(fail=1;fail<=16;fail++){
        nvmtl_phx_mark_open();
        assert(!active && !services && !marks && !g_phx_mark_conn);
        atomic_store(&g_state,1);
    }
    fail=0;
    for(bit=0;bit<64*X5_BIND_LEN;bit++){
        nvmtl_phx_mark_open();
        assert(!active && !services && !marks && !g_phx_mark_conn);
    }
    assert(bit==704);bit=-1;
    const unsigned before=opens;
    assert(!nvmtl_vk_surface_gpu_mark(0,0) && active==1 && !services);
    for(fail=17;fail<=20;fail++)assert(nvmtl_vk_surface_gpu_mark(1,1)!=0);
    fail=0;
    assert(!nvmtl_vk_surface_gpu_mark(11,1));
    assert(nvmtl_vk_surface_gpu_mark(12,2) && nvmtl_vk_surface_gpu_mark(0,1));
    atomic_store(&g_state,-1);
    assert(nvmtl_vk_surface_gpu_mark(1,1) && nvmtl_vk_surface_gpu_mark(0,0));
    assert(!nvmtl_vk_surface_gpu_mark(11,0));
    assert(marks==7 && opens==before+1 && !services);
    IOServiceClose(g_phx_mark_conn);assert(!active);
    puts("Surface mark transport, 24 fault cases, 704 alternate bindings refused");
    return 0;
}
