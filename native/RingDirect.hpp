#pragma once
#include "BootClient.hpp"
#include "RingTrial.hpp"
#include "X5Binding.h"
namespace x5ring {
template<class Transport> struct Direct {
    Transport &dev;
    explicit Direct(Transport &d):dev(d){}
    Direct(const Direct &)=delete;
    Direct &operator=(const Direct &)=delete;
    uint32_t handle{},ctx{},last{},io{};
    uint64_t mapped{};
    uint64_t len{};
    Trace trace{};
    bool call(uint32_t op,const uint64_t *in,uint32_t n,const void *data,size_t bytes,
              uint64_t *out,uint32_t want,void *dest=nullptr,size_t size=0){
        last=op;
        uint32_t got=want;
        size_t written=size;
        io=dev.exchange(op,in,n,data,bytes,out,got,dest,size?&written:nullptr);
        return !io && got==want && written==size;
    }
    uint64_t identity[X5_BIND_LEN]{};
    bool binding(){
        uint64_t request=X5_BIND_V1,data[X5_BIND_LEN]{};
        if(!call(X5_SEL_BINDING,&request,1,nullptr,0,data,X5_BIND_LEN) || !x5_binding_valid(data) ||
           data[X5_B_EPOCH]!=trace.epoch || !dev.matches(data))return false;
        if(identity[0])return x5_binding_same(identity,data);
        memcpy(identity,data,sizeof data);return true;
    }
    bool context(bool alloc){
        phxn_ctx in{alloc?PHX_AMDGPU_CTX_OP_ALLOC_CTX:PHX_AMDGPU_CTX_OP_FREE_CTX,0,ctx,0},out{};
        if(!call(PHXN_SEL_CTX,nullptr,0,&in,sizeof(in),nullptr,0,&out,sizeof(out)))return false;
        if(alloc && (!out.op || out.op>PHXN_MAX_CTX))return false;
        ctx=alloc?out.op:0;
        return true;
    }
    bool bind(uint64_t va,bool add){
        phxn_gem_va op{};
        op.handle=handle;
        op.operation=add?PHX_AMDGPU_VA_OP_MAP:PHX_AMDGPU_VA_OP_UNMAP;
        op.flags=add?15:0; // valid, read, write, executable
        op.va_address=va;
        op.map_size=sizeof(Arena);
        return call(PHXN_SEL_GEMVA,nullptr,0,&op,sizeof(op),nullptr,0);
    }
    bool progress(uint64_t *v){
        const uint64_t request=X5_PROGRESS_V1;
        return call(X5_SEL_PROGRESS,&request,1,nullptr,0,v,X5_PROGRESS_LEN);
    }
    bool submit(const Request &r,uint64_t &ticket){
        return call(PHXN_SEL_SUBMIT,nullptr,0,&r,sizeof(r),&ticket,1);
    }
    bool wait(uint64_t ticket,uint64_t *reply){
        const uint64_t args[]={ticket,PHXN_WAIT_CAP_NS,0};
        return call(PHXN_SEL_WAITSEQ,args,3,nullptr,0,reply,3);
    }
    bool unmap(){
        if(!mapped)return true;
        auto address=mapped;
        mapped=0;
        io=dev.unmap(handle,address);
        return !io;
    }
    ~Direct(){
        // On an ambiguous submission leave GPU mappings to the driver's
        // deferred close path. Only this task's CPU mapping is removed here.
        if(mapped)unmap();
    }
    bool run(unsigned rounds){
        if(rounds!=2 && rounds!=65)return false;
        x5client::Receipt r{};
        X5Layout layout{};
        if(!dev.connect() || !dev.epoch || !dev.stable(2) ||
           !x5client::BootClient<Transport>(dev,r).probe(layout))return false;
        trace.epoch=dev.epoch;
        uint64_t info[X5_PROGRESS_LEN]{};
        if(!binding() || !progress(info) || !x5_progress_valid(info) || info[X5_P_EPOCH]!=trace.epoch ||
           info[X5_P_SUBMIT] || !context(true))return false;
        phxn_gem_create_in bo{sizeof(Arena),4096,PHX_AMDGPU_GEM_DOMAIN_GTT,
                             PHX_AMDGPU_GEM_CREATE_CPU_ACCESS_REQUIRED};
        uint64_t out[4]{};
        if(!call(PHXN_SEL_BOCREATE,nullptr,0,&bo,sizeof(bo),out,4) ||
           !out[0] || out[0]>=PHXN_MAX_BOS || out[1]!=sizeof(Arena) ||
           out[2]!=PHX_AMDGPU_GEM_DOMAIN_GTT || !(out[3]&PHXN_PLACED_ZEROED))return false;
        handle=uint32_t(out[0]);
        uint64_t addr=0;
        io=dev.map(handle,addr,len);
        if(io || !addr)return false;
        mapped=addr;
        if(len!=sizeof(Arena) || (addr&4095))return false;
        auto &arena=*reinterpret_cast<Arena *>(uintptr_t(mapped));
        for(unsigned high=0;high<2;++high){
            const uint64_t base=high?highVA:lowVA;
            if(!dev.stable(2) || !bind(base,true))return false;
            for(unsigned i=0;i<rounds;++i){
                const Pattern pattern{mix(197,i+65*high),bool(high)};
                if(!pair(*this,arena,ctx,handle,pattern,bool(i%2),trace))return false;
            }
            if(!binding() || !bind(base,false))return false;
        }
        const uint64_t id=handle;
        if(!unmap() || !call(PHXN_SEL_BOFREE,&id,1,nullptr,0,nullptr,0) ||
           !context(false) || !dev.stable(2))return false;
        return trace.passed==4*rounds && trace.submits==trace.passed &&
            trace.waits==trace.passed && trace.graphics==2*rounds && trace.compute==2*rounds;
    }
};
}
