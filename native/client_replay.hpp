// SPDX-License-Identifier: MIT
// IOKit stand-ins for the original X5 submit and wait methods, used only in this executable.
#include <cstdlib>
#include "PhxPendingFences.h"
#include "X5Retire.hpp"
#include "ClientFunctions.inc"
#include "X5Memory.hpp"
#include "X5Slots.hpp"
#include "BoConstants.inc"
static constexpr uint64_t kVaMask=(1ull<<48)-1;
static constexpr int kMaxMaps=4096;
static void *IOMallocZero(size_t n){return calloc(1,n);}
static void IOFree(void *p,size_t){free(p);}
struct IOAccelPhxNativeClient {
    struct Map {
        bool used;
        uint32_t handle;
        uint64_t va,size,off;
        uint32_t flags;
    };
    std::vector<Map> maps=std::vector<Map>(kMaxMaps);
    PhxBringup *owner;
    bool closing=false,hello=true,ctx[PHXN_MAX_CTX+1]{};
    uint64_t x5Opened,emitted=0,lastSeq=0,x5Submits[2]{};
    IOLock mutex;
    IOLock *lock=&mutex;
    uint32_t vmid=1;
    IOMemoryDescriptor mem;
#include "BoFields.inc"
    std::vector<Bo> bos=std::vector<Bo>(PHXN_MAX_BOS);
    uint64_t gttUsed=0,visUsed=0,hiUsed=0,hostUsed=0;
    bool owned=false;
    int task=2;
    IOReturn clientMemoryForType(UInt32, IOOptionBits *, IOMemoryDescriptor **);
    IOReturn doBoImportHost(IOExternalMethodArguments *);
    Bo *findOwned(uint32_t);
    IOReturn doBoFree(IOExternalMethodArguments *);
    IOReturn doBoCreate(IOExternalMethodArguments *);
    void boRelease(Bo &);
    uint32_t fenceHandle=1;
    Bo fence{&mem,0,2,0,nullptr,false};
    explicit IOAccelPhxNativeClient(PhxBringup &g):owner(&g),x5Opened(g.x5Queues.epoch()){}
    IOMemoryDescriptor mapping;
    Bo object{&mapping,0,2,0,nullptr,false};
    uint32_t mappingHandle=0;
    Bo *findBo(uint32_t handle){
        if(owned)return findOwned(handle);
        if(mappingHandle && mappingHandle==handle)return &object;
        return handle==fenceHandle?&fence:nullptr;
    }
    bool privileged=false;
    // Compile the exact entry and selector switch. Keep untouched endpoints
    // unreachable in this storage-only harness, including raw debug writes.
    IOReturn externalMethod(uint32_t,IOExternalMethodArguments *,IOExternalMethodDispatch *,OSObject *,void *);
    IOReturn dispatchMethod(uint32_t,IOExternalMethodArguments *);
#define X5_UNMODELED(name) IOReturn name(IOExternalMethodArguments *) {assert(false && #name);return kIOReturnUnsupported;}
    unsigned marks=0;
    IOReturn doSurfGpuMark(IOExternalMethodArguments *a){
        assert(owner->lifecycle.held && shape(a,2,1,0,0));
        ++marks;
        a->scalarOutput[0]=0;
        return kIOReturnSuccess;
    }
    X5_UNMODELED(doQueryInfo)
    IOReturn doReadRegs(IOExternalMethodArguments *);
    X5_UNMODELED(doTopology)
    X5_UNMODELED(doDbgPspSubmit)
    IOReturn doDbgWriteReg(IOExternalMethodArguments *);
    X5_UNMODELED(doDbgVramWrite)
    IOReturn doDbgDoorbell(IOExternalMethodArguments *);
    X5_UNMODELED(doDbgSysMem)
    IOReturn doDbgAdoptQueue(IOExternalMethodArguments *);
    X5_UNMODELED(doDbgClaim)
#undef X5_UNMODELED
    unsigned routed=0;
    IOReturn route(uint32_t op,IOExternalMethodArguments &a){
        // IOConnectCallMethod keeps <= sizeof(io_struct_inband_t) inline.
        // The host descriptor token is opaque and must never be dereferenced.
        if(a.structureInputSize>4096)a.structureInputDescriptor=&a;
        if(a.structureOutputSize>4096)a.structureOutputDescriptor=&a;
        ++routed;
        const auto rc=externalMethod(op,&a,nullptr,nullptr,nullptr);
        assert(owner && !owner->lifecycle.held && !mutex.held);
        return rc;
    }
#include "BootDecls.inc"
    bool waitIdle();
    IOReturn doGemVa(IOExternalMethodArguments *);
    static uint64_t pageBase(uint32_t handle){return (uint64_t(handle)+0x1000)<<32;}
    IOReturn bind(Map m,bool allocate){
        phxn_gem_va request{};
        request.handle=m.handle;
        request.operation=allocate?PHX_AMDGPU_VA_OP_MAP:PHX_AMDGPU_VA_OP_UNMAP;
        request.flags=m.flags;
        request.va_address=m.va|((m.va>>47)?0xffff000000000000ull:0ull);
        request.map_size=m.size;request.offset_in_bo=m.off;
        IOExternalMethodArguments args{};
        args.structureInput=&request;args.structureInputSize=sizeof request;
        mapping.phys=pageBase(m.handle);
        object.size=mapping.length=1ull<<32;
        mappingHandle=m.handle;
        auto r=route(PHXN_SEL_GEMVA,args);
        mappingHandle=0;
        return r;
    }
    PhxPendingFences pendingFences;
    bool ensureVmid(){return owner->vmCtx(vmid);}
    bool loseAtFlush=false;
    void flushBos(){assert(lock->held);if(loseAtFlush)owner->vmFaulted=true;}
    void retireFences(uint64_t,bool=true);
    bool ibCovered(uint64_t,uint64_t);
    IOReturn doSubmit(IOExternalMethodArguments *);
    IOReturn doWaitSeq(IOExternalMethodArguments *);
    IOReturn doIdleSample(IOExternalMethodArguments *);
    IOReturn doX5Binding(IOExternalMethodArguments *);
    IOReturn doX5Progress(IOExternalMethodArguments *);
    IOReturn doCtx(IOExternalMethodArguments *);
    IOReturn context(uint32_t op,uint32_t id,uint32_t &value){
        const phxn_ctx in{op,0,id,0};
        phxn_ctx out{};
        IOExternalMethodArguments a{};
        a.structureInput=&in;a.structureInputSize=sizeof(in);
        a.structureOutput=&out;a.structureOutputSize=sizeof(out);
        const auto r=route(PHXN_SEL_CTX,a);
        if(!r)value=out.op;
        return r;
    }
    IOReturn progress(uint64_t out[X5_PROGRESS_LEN],uint64_t ver=X5_PROGRESS_V1){
        IOExternalMethodArguments args{};
        args.scalarInputCount=1;args.scalarInput=&ver;
        args.scalarOutputCount=X5_PROGRESS_LEN;args.scalarOutput=out;
        return route(X5_SEL_PROGRESS,args);
    }
    IOReturn submit(const void *data,size_t size,uint64_t &out){
        IOExternalMethodArguments args{};
        args.structureInput=data;
        args.structureInputSize=uint32_t(size);
        args.scalarOutput=&out;
        args.scalarOutputCount=1;
        return route(PHXN_SEL_SUBMIT,args);
    }
    IOReturn wait(uint64_t target,uint64_t out[3],uint64_t timeout=0){
        uint64_t in[]={target,timeout,0};
        IOExternalMethodArguments args{};
        args.scalarInput=in;
        args.scalarOutput=out;
        args.scalarInputCount=args.scalarOutputCount=3;
        return route(PHXN_SEL_WAITSEQ,args);
    }
};
#include "Client.inc"
#include "BootSelectors.inc"

static void clientTest(PhxBringup &g,bool gfx){
    IOAccelPhxNativeClient c(g);
    const bool originalDebug=g.debug;
    g.debug=true;
    uint64_t fence[2]={12,13},out[3]{},seq=41,progress[X5_PROGRESS_LEN]{};
    assert(c.progress(progress,0)==kIOReturnBadArgument);
    assert(!c.progress(progress) && x5_progress_valid(progress) && !progress[X5_P_SUBMIT]);
    c.fence.kva=reinterpret_cast<uint8_t *>(fence);
    c.fence.size=sizeof fence;
    struct {phxn_cs_in h;phxn_cs_ib ib[2];} packet{};
    packet.h={PHXN_ABI_VERSION,1,2,PHXN_CS_HAS_FENCE,1,8,0};
    for(auto &ib:packet.ib)ib={0,0,0xffff800000000ff0ull,32,uint32_t(!gfx),0,0};
    auto issue=[&](){return c.submit(&packet,sizeof packet,seq);};
    assert(issue()==kIOReturnNotFound);
    uint32_t id=0;
    assert(!c.context(PHX_AMDGPU_CTX_OP_ALLOC_CTX,0,id) && id==1);
    for(unsigned i=2;i<=PHXN_MAX_CTX;++i)
        assert(!c.context(PHX_AMDGPU_CTX_OP_ALLOC_CTX,0,id) && id==i);
    assert(c.context(PHX_AMDGPU_CTX_OP_ALLOC_CTX,0,id)==kIOReturnNoResources);
    for(unsigned i=2;i<=PHXN_MAX_CTX;++i)
        assert(!c.context(PHX_AMDGPU_CTX_OP_FREE_CTX,i,id));
    assert(c.context(PHX_AMDGPU_CTX_OP_FREE_CTX,0,id)==kIOReturnNotFound);
    constexpr uint64_t va=0x800000000000ull;
    const auto exec=PHX_AMDGPU_VM_PAGE_EXECUTABLE;
    IOAccelPhxNativeClient::Map first{true,2,va,4096,0,exec},second{true,3,va+4096,4096,0,0};
    assert(!c.bind(first,true));
    assert(c.bind(first,true)==kIOReturnBadArgument);
    assert(issue()==kIOReturnBadArgument);
    assert(!c.bind(second,true));
    assert(issue()==kIOReturnBadArgument);
    assert(!c.bind(second,false));
    second.flags=exec;
    assert(!c.bind(second,true));
    assert((*g.vmPte(g.vm[0],va,false)&kPtAddrMask)==c.pageBase(2));
    assert((*g.vmPte(g.vm[0],va+4096,false)&kPtAddrMask)==c.pageBase(3));
    packet.ib[1].ip_type^=1;
    assert(issue()==kIOReturnUnsupported);
    packet.ib[1].ip_type^=1;
    packet.h.fence_offset=16;
    assert(issue()==kIOReturnBadArgument);
    packet.h.fence_offset=8;
    assert(seq==41 && !c.emitted && fence[1]==13 && c.mem.refs==1);
    const auto before=g.gSeq;
    assert(issue()==kIOReturnSuccess && seq==before+1 && c.emitted==seq);
    assert(c.x5Submits[gfx]==1 && !c.x5Submits[!gfx]);
    assert(c.bind(first,false)==kIOReturnBusy && g.vmPte(g.vm[0],va,false)[0]);
    assert(c.wait(seq+1,out)==kIOReturnBadArgument);
    assert(c.wait(seq,out)==kIOReturnSuccess && out[0]==1 && out[1]==before && out[2]==seq);
    assert(fence[1]==13 && c.mem.refs==2);
    for(unsigned extra:{0u,1u,100000000u}){
        preempt=extra;
        delayedSeq=seq;
        onDelay=&g.fbAper->at(g.gq[gfx].fenceOff);
        assert(c.wait(seq,out,25000)==kIOReturnSuccess && out[0]==1 && out[1]==before && out[2]==seq);
        assert(!onDelay && c.mem.refs==2 && c.pendingFences.head && fence[1]==13);
        // Independent test clock and pre-completion state.
        complete(g,gfx,before);
        preempt=0;
    }
    delayedSeq=seq;
    onDelay=&g.fbAper->at(g.gq[gfx].fenceOff);
    c.mutex.flip=&c.closing;
    c.mutex.skip=1;
    assert(c.wait(PHXN_SEQ_LAST,out,25001)==kIOReturnNotOpen && !c.mutex.held && !onDelay);
    assert(c.mem.refs==2 && c.pendingFences.head && fence[1]==13);
    c.closing=false;
    c.loseAtFlush=true;
    assert(c.wait(PHXN_SEQ_LAST,out)==kIOReturnIOError && !c.mutex.held);
    assert(c.mem.refs==2 && c.pendingFences.head && fence[1]==13);
    c.loseAtFlush=false;
    g.vmFaulted=false; // test fixture reset, never part of the driver
    assert(c.wait(PHXN_SEQ_LAST,out)==kIOReturnSuccess && !out[0] && out[1]==seq && out[2]==seq);
    assert(c.mem.refs==1 && !c.pendingFences.head && fence[1]==seq && fence[0]==12);
    assert(!c.bind(first,false) && !c.bind(second,false));
    assert(!*g.vmPte(g.vm[0],va,false) && !*g.vmPte(g.vm[0],va+4096,false));
    assert(!c.context(PHX_AMDGPU_CTX_OP_FREE_CTX,1,id));
    assert(c.context(PHX_AMDGPU_CTX_OP_FREE_CTX,1,id)==kIOReturnNotFound);
    assert(!c.context(PHX_AMDGPU_CTX_OP_ALLOC_CTX,0,id) && id==1);
    ++c.x5Opened;
    assert(c.wait(seq,out)==kIOReturnNotReady);
    assert(c.progress(progress)==kIOReturnNotReady);
    assert(!c.mutex.held);
    g.debug=originalDebug;
}
