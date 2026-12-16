// SPDX-License-Identifier: MIT
// IOKit stand-ins for the original X5 submit and wait methods, used only in this executable.
#include <cstdlib>
#include "PhxPendingFences.h"
#include "ClientFunctions.inc"
static constexpr uint64_t kVaMask=(1ull<<48)-1;
static constexpr int kMaxMaps=4096;
class IOMemoryDescriptor {
public:
    unsigned refs=1;
    void retain(){++refs;}
    void release(){assert(refs>1);--refs;}
};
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
    uint32_t vmid=91;
    IOMemoryDescriptor mem;
    struct Bo {uint8_t *kva;uint64_t size;IOMemoryDescriptor *md;};
    uint32_t fenceHandle=1;
    Bo fence{nullptr,0,&mem};
    explicit IOAccelPhxNativeClient(PhxBringup &g):owner(&g),x5Opened(g.x5Queues.epoch()){}
    Bo *findBo(uint32_t handle){return handle==fenceHandle?&fence:nullptr;}
    PhxPendingFences pendingFences;
    bool ensureVmid(){return owner->vmCtx(vmid);}
    void flushBos(){assert(lock->held);}
    void retireFences(uint64_t,bool=true);
    bool ibCovered(uint64_t,uint64_t);
    IOReturn doSubmit(IOExternalMethodArguments *);
    IOReturn doWaitSeq(IOExternalMethodArguments *);
    IOReturn submit(const void *data,size_t size,uint64_t &out){
        IOExternalMethodArguments args{};
        args.structureInput=data;
        args.structureInputSize=uint32_t(size);
        args.scalarOutput=&out;
        args.scalarOutputCount=1;
        IOLockLock(lock);
        auto r=doSubmit(&args);
        IOLockUnlock(lock);
        return r;
    }
    IOReturn wait(uint64_t target,uint64_t out[3]){
        uint64_t in[]={target,0,0};
        IOExternalMethodArguments args{};
        args.scalarInput=in;
        args.scalarOutput=out;
        args.scalarInputCount=args.scalarOutputCount=3;
        return doWaitSeq(&args);
    }
};
#include "Client.inc"

static void clientTest(PhxBringup &g,bool gfx){
    IOAccelPhxNativeClient c(g);
    uint64_t fence[2]={12,13},out[3]{},seq=41;
    c.fence.kva=reinterpret_cast<uint8_t *>(fence);
    c.fence.size=sizeof fence;
    struct {phxn_cs_in h;phxn_cs_ib ib[2];} packet{};
    packet.h={PHXN_ABI_VERSION,1,2,PHXN_CS_HAS_FENCE,1,8,0};
    for(auto &ib:packet.ib)ib={0,0,0xffff800000000ff0ull,32,uint32_t(!gfx),0,0};
    auto issue=[&](){return c.submit(&packet,sizeof packet,seq);};
    assert(issue()==kIOReturnNotFound);
    c.ctx[1]=true;
    constexpr uint64_t va=0x800000000000ull;
    const auto exec=PHX_AMDGPU_VM_PAGE_EXECUTABLE;
    c.maps[0]={true,2,va,4096,0,exec};
    assert(issue()==kIOReturnBadArgument);
    c.maps[1]={true,3,va+4096,4096,0,0};
    assert(issue()==kIOReturnBadArgument);
    c.maps[1].flags=exec;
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
    assert(c.wait(seq+1,out)==kIOReturnBadArgument);
    assert(c.wait(seq,out)==kIOReturnSuccess && out[0]==1 && out[1]==before && out[2]==seq);
    assert(fence[1]==13 && c.mem.refs==2);
    complete(g,gfx,seq);
    assert(c.wait(PHXN_SEQ_LAST,out)==kIOReturnSuccess && !out[0] && out[1]==seq && out[2]==seq);
    assert(c.mem.refs==1 && !c.pendingFences.head && fence[1]==seq && fence[0]==12);
    ++c.x5Opened;
    assert(c.wait(seq,out)==kIOReturnNotReady);
    assert(!c.mutex.held);
}
