#pragma once
#include "X5Layout.h"
#include "X5Payloads.hpp"
namespace x5 {
// A read-only diagnostic on the original service, independent of the
// scalar outputs of failed Mach calls. One attempt per wake generation.
// Omit it if any field cannot fit into a nonnegative CFNumber.
inline uint64_t pspStop(uint64_t epoch, unsigned ordinal, uint32_t status) {
    if (!epoch || epoch>0x7fffffu || !ordinal || ordinal>20 || !status) return 0;
    return (epoch<<40) | (uint64_t(ordinal)<<32) | status;
}
inline uint32_t pspFailure(uint64_t record, uint64_t epoch, unsigned ordinal) {
    return record && record==pspStop(epoch,ordinal,uint32_t(record)) ? uint32_t(record) : 0;
}
// Record a completed TOC size disagreement separately from a PSP error.
// Zero bytes is meaningful, so the nonzero wake is the validity marker.
inline uint64_t tmrStop(uint64_t epoch, uint32_t bytes) {
    return epoch && epoch<=0x7fffffffu && bytes!=X5_TMR_LEN ? (epoch<<32)|bytes : 0;
}
inline bool tmrMismatch(uint64_t record,uint64_t epoch,uint32_t &bytes) {
    if(!record || record!=tmrStop(epoch,uint32_t(record)))return false;
    bytes=uint32_t(record);
    return true;
}
inline bool pspWords(const uint64_t *in,uint32_t count,uint32_t *out) {
    if(!in || !out || count!=7)return false;
    for(unsigned i=0;i<7;i++)if(in[i]>UINT32_MAX)return false;
    for(unsigned i=0;i<6;i++)out[i]=uint32_t(in[i+1]);
    return true;
}
inline bool pspSlot(uint32_t wptr,uint32_t ring,uint32_t frame,uint32_t counter,uint32_t &slot) {
    if(!frame || !ring || ring%frame || wptr>=ring || wptr%frame || counter==UINT32_MAX)return false;
    slot=wptr/frame;
    return true;
}
// All transitions occur under the PSP lock. Readiness is published to queue adoption.
class Startup {
    unsigned index{0},used{0};
    uint32_t crc{~0u};
    bool broken{false};
    uint32_t online{0};
public:
    enum class Step { Toc,Reserve,Load,Autoload,Enable,Ready,Failed };
    unsigned command() const {return !broken && index<20 ? index+1 : 0;}
    Step step() const {
        if(broken)return Step::Failed;
        if(!index)return Step::Toc;
        if(index==1)return Step::Reserve;
        if(index<19)return Step::Load;
        if(index==19)return Step::Autoload;
        return index==20?Step::Enable:Step::Ready;
    }
    bool ready() const {return __atomic_load_n(&online,__ATOMIC_ACQUIRE)!=0;}
    void reset(){
        __atomic_store_n(&online,0u,__ATOMIC_RELEASE);
        index=used=0;crc=~0u;broken=false;
    }
    void fail(){broken=true;__atomic_store_n(&online,0u,__ATOMIC_RELEASE);}
    const Payload *pending() const {
        if(step()==Step::Toc)return payloads;
        if(step()==Step::Load)return &payloads[index-1];
        return nullptr;
    }
    bool stage(uint32_t dst,const void *data,uint32_t n){
        const auto *p=pending();
        if(!p || !data || !n || n>4096 || (n&3) || dst!=p->offset+used || n>p->size-used)return false;
        const auto *src=static_cast<const uint8_t *>(data);
        for(unsigned i=0;i<n;i++){
            crc^=src[i];
            for(unsigned j=0;j<8;j++)crc=(crc>>1)^(0xedb88320u & (0u-(crc&1u)));
        }
        used+=n;
        if(used==p->size && ~crc!=p->crc){fail();return false;}
        return true;
    }
    bool permits(Step op,uint32_t type=0,uint32_t off=0,uint32_t len=0) const {
        if(op!=step() || op==Step::Ready || op==Step::Failed)return false;
        const auto *p=pending();
        if(!p)return !type && !off && !len;
        return used==p->size && ~crc==p->crc && p->kind==type && p->offset==off && p->size==len;
    }
    bool complete(Step op,bool transport,uint64_t result){
        if(op!=step() || op==Step::Failed || op==Step::Ready || !transport || result!=(op==Step::Enable?1u:0u)){
            fail();return false;
        }
        if(const auto *p=pending();p && !permits(op,p->kind,p->offset,p->size)){fail();return false;}
        ++index;used=0;crc=~0u;
        if(step()==Step::Ready)__atomic_store_n(&online,1u,__ATOMIC_RELEASE);
        return true;
    }
};
}
