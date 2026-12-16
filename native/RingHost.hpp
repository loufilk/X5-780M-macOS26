#pragma once
// Host implementation of the same bounded call boundary as the Darwin tool.
// BO allocation and memory mapping are test storage, never IOKit pointers.
namespace lab {
struct RingHost {
    PhxBringup &gpu;
    IOAccelPhxNativeClient c;
    uint64_t epoch;
    alignas(4096) Arena storage{};
    Engine engine;
    bool allocated=false,mapped=false,bound=false;
    unsigned calls=0,maps=0,unmaps=0,frees=0;
    explicit RingHost(PhxBringup &g):gpu(g),c(g),epoch(g.x5Epoch()),engine{g,c,storage,0}{
        c.hello=false;c.privileged=true;
        gpu.debug=true;
    }
    ~RingHost(){
        c.retireFences(UINT64_MAX,false);
        gpu.debug=false;
    }
    bool connect(){return !c.hello;}
    bool stable(uint64_t state){return gpu.startup==state && epoch==gpu.x5Epoch();}
    uint32_t call(uint32_t op,const uint64_t *in,uint32_t n,const uint8_t *p,
                  uint32_t bytes,uint64_t *out,uint32_t &count){
        return exchange(op,in,n,p,bytes,out,count,nullptr,nullptr);
    }
    uint32_t map(uint32_t handle,uint64_t &addr,uint64_t &size){
        assert(handle==1 && allocated && !mapped);
        ++maps;mapped=true;addr=uintptr_t(&storage);size=sizeof(storage);return 0;
    }
    uint32_t unmap(uint32_t handle,uint64_t addr){
        assert(handle==1 && allocated && mapped && addr==uintptr_t(&storage));
        ++unmaps;mapped=false;return 0;
    }
    uint32_t exchange(uint32_t op,const uint64_t *in,uint32_t n,const void *data,
                      size_t bytes,uint64_t *out,uint32_t &count,void *dest,size_t *size){
        ++calls;
        IOExternalMethodArguments a{};
        a.scalarInputCount=n;a.scalarInput=in;
        a.scalarOutputCount=count;a.scalarOutput=out;
        a.structureInput=data;a.structureInputSize=uint32_t(bytes);
        a.structureOutput=dest;a.structureOutputSize=size?uint32_t(*size):0;
        assert(op==PHXN_SEL_HELLO || c.hello);
        switch(op){
        case PHXN_SEL_HELLO:return c.doHello(&a);
        case X5_SEL_LAYOUT:return c.doX5Layout(&a);
        case X5_SEL_PROGRESS:return c.doX5Progress(&a);
        case PHXN_SEL_CTX:return c.doCtx(&a);
        case PHXN_SEL_BOCREATE:{
            assert(!allocated && !n && count==4 && bytes==sizeof(phxn_gem_create_in));
            const auto &bo=*static_cast<const phxn_gem_create_in *>(data);
            assert(bo.bo_size==sizeof(Arena) && bo.alignment==4096 && bo.domains==2 &&
                   bo.domain_flags==PHX_AMDGPU_GEM_CREATE_CPU_ACCESS_REQUIRED);
            c.fenceHandle=1;c.fence.kva=reinterpret_cast<uint8_t *>(&storage);
            c.fence.size=sizeof(Arena);allocated=true;
            out[0]=1;out[1]=sizeof(Arena);out[2]=2;out[3]=PHXN_PLACED_ZEROED;
            return 0;
        }
        case PHXN_SEL_GEMVA:{
            assert(allocated && mapped && !count && !n && bytes==sizeof(phxn_gem_va));
            const auto &v=*static_cast<const phxn_gem_va *>(data);
            assert(v.handle==1 && v.map_size==sizeof(Arena) && !v.offset_in_bo);
            assert(v.va_address==lowVA || v.va_address==highVA);
            assert(v.operation==(bound?2u:1u));
            engine.base=v.va_address;
            if(c.bind({true,1,v.va_address&kVaMask,v.map_size,0,v.flags},!bound))return 1;
            bound=!bound;return 0;
        }
        case PHXN_SEL_SUBMIT:
            assert(bound && mapped && !n && count==1 && bytes==sizeof(Request));
            return engine.submit(*static_cast<const Request *>(data),*out)?0:1;
        case PHXN_SEL_WAITSEQ:
            assert(bound && mapped && n==3 && count==3 && !bytes && !in[2] && in[1]==PHXN_WAIT_CAP_NS);
            return c.doWaitSeq(&a);
        case PHXN_SEL_BOFREE:
            assert(allocated && !mapped && !bound && n==1 && *in==1 && !bytes && !count);
            ++frees;allocated=false;return 0;
        default:assert(false);return 1;
        }
    }
};
}
