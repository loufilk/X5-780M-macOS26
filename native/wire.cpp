// SPDX-License-Identifier: MIT
// Exercise the actual Mesa C marshaller against extracted Phoenix methods.
// The BO store, IOKit channel, MMIO, PM4 and signals are all host models.
#include <cerrno>
#define X5_WIRE 1
#include "ring_replay.cpp"
#include "ac_darwin_kext.h"
namespace wire {
using namespace x5ring;
static lab::RingHost *endpoint;
static int invoke(void *opaque,uint32_t op,const uint64_t *in,uint32_t n,const void *data,size_t bytes,
                  uint64_t *out,uint32_t *count,void *dest,size_t *size) {
    auto &h=*static_cast<lab::RingHost *>(opaque);
    uint32_t unused=0;
    return int(h.exchange(op,in,n,data,bytes,out,count?*count:unused,dest,size));
}
static int map(void *opaque,uint32_t id,void **address,size_t *size) {
    uint64_t v=0,n=0;
    int r=int(static_cast<lab::RingHost *>(opaque)->map(id,v,n));
    *address=reinterpret_cast<void *>(uintptr_t(v));
    *size=n;
    return r;
}
static int unmap(void *opaque,uint32_t id,void *address) {
    return int(static_cast<lab::RingHost *>(opaque)->unmap(id,uintptr_t(address)));
}
struct Client {
    acd_kext *k=nullptr;
    uint32_t ctx=0;
    acd_bo_created bo{};
    void *address=nullptr;
    size_t size=0;
    Trace trace{};
    explicit Client(lab::RingHost &h) {
        assert(!endpoint);
        endpoint=&h;
        assert(!acd_kext_open(&k) && k);
        acd_hello v{};
        assert(!acd_kext_hello(k,&v));
        assert(v.abi==1 && v.minor==12 && v.vmid==8 && v.max_ibs==64 && v.build==34);
        assert(acd_kext_x5_live(k) && !acd_kext_x5_pin(k,&h.gpu.x5Topology));
        uint64_t v1[X5_BIND_LEN]{};
        assert(!acd_kext_x5_binding(k,v1) && x5_binding_valid(v1));
        assert(v1[X5_B_SERVICE]==1001 && v1[X5_B_PARENT]==1004 && v1[X5_B_EPOCH]==h.gpu.x5Epoch());
        trace.epoch=v1[X5_B_EPOCH];
        n48n_ctx in{AMDGPU_CTX_OP_ALLOC_CTX,0,0,0},out{};
        assert(!acd_kext_ctx(k,&in,&out) && out.op==1);
        ctx=out.op;
        n48n_gem_create_in req{sizeof(Arena),4096,AMDGPU_GEM_DOMAIN_GTT,AMDGPU_GEM_CREATE_CPU_ACCESS_REQUIRED};
        assert(!acd_kext_bo_create(k,&req,&bo) && bo.handle==1 && bo.size==sizeof(Arena));
        assert(!acd_kext_bo_map(k,bo.handle,&address,&size) && address==&h.storage && size==sizeof(Arena));
    }
    Client(const Client &)=delete;
    ~Client() {
        assert(!acd_kext_bo_unmap(k,bo.handle,address));
        assert(!acd_kext_bo_free(k,bo.handle));
        n48n_ctx in{AMDGPU_CTX_OP_FREE_CTX,0,ctx,0},out{};
        assert(!acd_kext_ctx(k,&in,&out));
        acd_kext_destroy(k);
        endpoint=nullptr;
    }
    void bind(uint64_t base,bool add) {
        drm_amdgpu_gem_va in{};
        in.handle=bo.handle;
        in.operation=add?AMDGPU_VA_OP_MAP:AMDGPU_VA_OP_UNMAP;
        in.flags=add?15:0;
        in.va_address=base;
        in.map_size=size;
        assert(!acd_kext_gem_va(k,&in));
    }
    bool progress(uint64_t *out) {return !acd_kext_x5_progress(k,out);}
    bool submit(const Request &req,uint64_t &ticket) {
        drm_amdgpu_cs_chunk_ib ib{};
        ib.va_start=req.ib.va_start;
        ib.ib_bytes=req.ib.ib_bytes;
        ib.ip_type=req.ib.ip_type;
        drm_amdgpu_cs_chunk_fence fenceInfo{req.header.fence_handle,req.header.fence_offset};
        drm_amdgpu_cs_chunk chunks[]={{AMDGPU_CHUNK_ID_IB,sizeof(ib)/4,uintptr_t(&ib)},
                                      {AMDGPU_CHUNK_ID_FENCE,sizeof(fenceInfo)/4,uintptr_t(&fenceInfo)}};
        uint64_t v[]={uintptr_t(chunks),uintptr_t(chunks+1)};
        acd_cs_plan plan{};
        assert(!acd_cs_plan_init(&plan,ctx,0,2,v));
        int result=acd_kext_submit(k,&plan,&ticket);
        acd_cs_plan_fini(&plan);
        return result==0;
    }
    bool wait(uint64_t ticket,uint64_t *v) {
        bool busy=true;
        acd_wait_status status{};
        if(acd_kext_wait_seq(k,ticket,UINT64_MAX,&busy,&status))return false;
        v[0]=busy;v[1]=status.retired;v[2]=status.emitted;
        return true;
    }
};
void exercise(PhxBringup &g) {
    assert(g.vmidAlloc()==1);
    lab::RingHost h(g);
    {
        Client c(h);
        for(unsigned high=0;high<2;++high) {
            const uint64_t base=high?highVA:lowVA;
            c.bind(base,true);
            for(unsigned i=0;i<65;++i) {
                Pattern pattern{mix(199,i+65*high),bool(high)};
                assert(pair(c,h.storage,c.ctx,c.bo.handle,pattern,bool(i%2),c.trace));
                assert(!h.c.pendingFences.head && h.view && h.view->refs==2 && c.trace.last==g.gSeq);
            }
            c.bind(base,false);
        }
        uint64_t status[X5_BIND_LEN]{};
        assert(!acd_kext_x5_binding(c.k,status));
        assert(status[X5_B_EPOCH]==c.trace.epoch && status[X5_B_SERVICE]==g.serviceID);
        assert(c.trace.passed==260 && c.trace.graphics==130 && c.trace.compute==130);
    }
    assert(h.maps==1 && h.unmaps==1 && h.frees==1 && !h.c.ctx[1] && !h.bound);
    assert(h.engine.submitted==260 && g.vmidFree(1,g.gSeq));
    assert(h.calls==923 && !h.view && !x5Memory.used && !h.c.gttUsed && h.c.liveBos.firstFree()==1);
    puts("Mesa allocator and mapping lifecycle balanced");
    printf("Mesa wire host replay: 260 IBs, 1064960 dwords, %u calls, hardware=false\n",h.calls);
}
}
extern "C" int acd_mock_open(acd_kext **){return -ENODEV;}
extern "C" int acd_kext_open_iokit(acd_kext **out){
    acd_kext_ops ops{};
    ops.call=wire::invoke;ops.map=wire::map;ops.unmap=wire::unmap;
    *out=acd_kext_create(&ops,wire::endpoint);
    return *out?0:-ENOMEM;
}
int main(){
    Memory aperture;
    PhxBringup gpu(aperture);
    startVerified(gpu);
    MesHost h(gpu);
    assert(!startMes(h));h.verify();
    wire::exercise(gpu);
}
