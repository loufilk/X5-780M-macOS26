// Headless diagnostic for an already initialized, paired development service.
// No service loading, arbitrary packets, custom addresses, or register writes.
#include "Device.hpp"
#include "RingTrial.hpp"
#include <stdio.h>
#include <unistd.h>
namespace x5ring {
struct Direct {
    x5client::Device dev;
    uint32_t handle{},ctx{},last{},io{};
    mach_vm_address_t mapped{};
    mach_vm_size_t len{};
    Trace trace{};
    bool call(uint32_t op,const uint64_t *in,uint32_t n,const void *data,size_t bytes,
              uint64_t *out,uint32_t want,void *dest=nullptr,size_t size=0){
        last=op;
        uint32_t got=want;
        size_t written=size;
        io=IOConnectCallMethod(dev.port,op,in,n,data,bytes,out,&got,dest,size?&written:nullptr);
        return !io && got==want && written==size;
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
        io=IOConnectUnmapMemory64(dev.port,handle,mach_task_self(),address);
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
           !x5client::BootClient(dev,r).probe(layout))return false;
        trace.epoch=dev.epoch;
        uint64_t info[X5_PROGRESS_LEN]{};
        if(!progress(info) || !x5_progress_valid(info) || info[X5_P_EPOCH]!=trace.epoch ||
           info[X5_P_SUBMIT] || !context(true))return false;
        phxn_gem_create_in bo{sizeof(Arena),4096,PHX_AMDGPU_GEM_DOMAIN_GTT,
                             PHX_AMDGPU_GEM_CREATE_CPU_ACCESS_REQUIRED};
        uint64_t out[4]{};
        if(!call(PHXN_SEL_BOCREATE,nullptr,0,&bo,sizeof(bo),out,4) ||
           !out[0] || out[0]>=PHXN_MAX_BOS || out[1]!=sizeof(Arena) ||
           out[2]!=PHX_AMDGPU_GEM_DOMAIN_GTT || !(out[3]&PHXN_PLACED_ZEROED))return false;
        handle=uint32_t(out[0]);
        mach_vm_address_t addr=0;
        io=IOConnectMapMemory64(dev.port,handle,mach_task_self(),&addr,&len,kIOMapAnywhere);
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
            if(!bind(base,false))return false;
        }
        const uint64_t id=handle;
        if(!unmap() || !call(PHXN_SEL_BOFREE,&id,1,nullptr,0,nullptr,0) ||
           !context(false) || !dev.stable(2))return false;
        return trace.passed==4*rounds && trace.submits==trace.passed &&
            trace.waits==trace.passed && trace.graphics==2*rounds && trace.compute==2*rounds;
    }
};
}
int main(int argc,const char **argv){
    if(argc!=3 || strcmp(argv[2],"--acknowledge-device-writes") || geteuid()!=0)return 2;
    const unsigned rounds=!strcmp(argv[1],"--fixed-x5")?2:!strcmp(argv[1],"--repeat-x5")?65:0;
    if(!rounds)return 2;
    x5ring::Direct driver;
    const bool ok=driver.run(rounds);
    const auto &s=driver.trace;
    printf("{\"mode\":\"direct-ib\",\"ok\":%s,\"epoch\":%llu,\"first\":%llu,\"last\":%llu,"
           "\"graphics\":%u,\"compute\":%u,\"submits\":%u,\"waits\":%u,\"passed\":%u,"
           "\"words\":%u,\"phase\":%u,\"mismatch\":%u,\"selector\":%u,\"io_result\":%u}\n",
           ok?"true":"false",(unsigned long long)s.epoch,(unsigned long long)s.first,
           (unsigned long long)s.last,s.graphics,s.compute,s.submits,s.waits,s.passed,
           s.passed*x5ring::words,s.phase,s.mismatch,driver.last,driver.io);
    return ok?0:1;
}
