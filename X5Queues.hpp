#pragma once
#include "X5Layout.h"
#include "amd/phx_topology.h"
namespace x5 {
// Phoenix GC 11.0.1, dword indices. Read only after the MES probes.
struct Gc {
    uint32_t sa,userSa,rb,userRb,gb;
    bool operator==(const Gc &b) const {
        return sa==b.sa && userSa==b.userSa && rb==b.rb && userRb==b.userRb && gb==b.gb;
    }
};
template<class Read> inline Gc readGc(Read r) {
    return {r(0x1260+0xfe9),r(0xa000+0x5b92),r(0x1260+0x13dd),r(0xa000+0x5b94),r(0x1260+0x13de)};
}
inline bool topology(const Gc &a,const Gc &b,phx_topology &out) {
    if (!(a==b) || a.gb!=0x242) return false;
    const uint32_t samples[]={a.sa,a.userSa,a.rb,a.userRb};
    for(uint32_t x:samples)
        if (x==UINT32_MAX || x==0xdeadbeef) return false;
    // The Windows Vulkan capture for 1002:1900:BA / 1d05:5008 reported
    // 1 SE, 2 SA, 6 CU per SA, all 12 active. Do not infer RB state from CU.
    if(((a.sa|a.userSa)>>8)&3) return false;
    const uint32_t mask=(~((a.rb|a.userRb)>>4))&15;
    if(!mask) return false;
    phx_topology t{};
    t.version=PHX_TOPOLOGY_VERSION; t.flags=PHX_TOPOLOGY_CAPTURED|PHX_TOPOLOGY_RUNTIME_READY;
    t.vendor=0x1002; t.device=0x1900; t.revision=0xba; t.subvendor=0x1d05; t.subdevice=0x5008;
    t.num_shader_engines=1; t.num_shader_arrays_per_engine=2; t.num_cu_per_sh=6;
    t.num_rb_pipes=4; t.enabled_rb_pipes_mask=mask; t.cu_active_number=12;
    t.cu_bitmap[0][0]=t.cu_bitmap[0][1]=0x3f;
    if(!phx_topology_valid(&t)) return false;
    out=t; return true;
}

// Poll for the first 200 us and the last sub-ms remainder. Delays use the measured interval,
// including preemption. Values are in microseconds, 0 means stop.
inline unsigned waitUs(uint64_t elapsedNs,uint64_t limitNs) {
    if(elapsedNs>=limitNs) return 0;
    const uint64_t left=limitNs-elapsedNs;
    if(elapsedNs>=200000 && left>=1000000) return 1000;
    return left<25000?unsigned((left+999)/1000):25;
}
// Updates are serialized by the lifecycle writer or gpuLock. Clients
// observe only the published mask. Epoch zero means permanently blocked.
class Queues {
    uint32_t mask{0};
    uint64_t generation{1};
    bool parked{false};
public:
    uint64_t epoch() const { return generation; }
    uint32_t bits() const { return __atomic_load_n(&mask,__ATOMIC_ACQUIRE); }
    bool current(uint64_t ticket) const {return !parked && ticket && ticket==generation;}
    bool ready() const { return bits()==3; }
    bool canAdopt(unsigned q) const { return q<2 && generation && !parked && !(bits()&(1u<<q)); }
    bool accept(unsigned q) {
        if(!canAdopt(q)) return false;
        __atomic_store_n(&mask,bits()|(1u<<q),__ATOMIC_RELEASE);
        return true;
    }
    void sleep(bool idle) {
        if(parked) return;
        parked=true;
        __atomic_store_n(&mask,0u,__ATOMIC_RELEASE);
        if(!idle || generation==UINT64_MAX) generation=0;
        else if(generation) ++generation;
    }
    bool wake(bool layoutOk) {
        if (!generation || !layoutOk) return false;
        parked=false;return true;
    }
};
// A fence in the active window can only acknowledge work from this engine.
// A stale value below the window retires nothing. The latest value is the fast path.
template<class Queue> inline uint64_t completedOn(const Queue &q,uint64_t value,uint64_t last,uint64_t issued) {
    if(value>last || last>issued || value==UINT64_MAX)return 0;
    if(value==last || q.head==q.tail || value<q.fseq[q.head&63])return value;
    const uint32_t span=q.tail-q.head;
    for(uint32_t n=0;n<span && n<64;n++)if(q.fseq[(q.head+n)&63]==value)return value;
    return 0;
}
inline bool drained(uint64_t done,uint64_t newest,uint64_t submitted) {
    return done!=UINT64_MAX && done==newest && done<=submitted;
}
}
