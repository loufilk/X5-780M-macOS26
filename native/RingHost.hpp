#pragma once
// Host implementation of the same bounded call boundary as the Darwin tool.
// Real allocator, descriptor lookup and map handlers. Only the descriptor's
// backing storage and the operating system callbacks are substituted here.
namespace lab {
struct RingHost {
    PhxBringup &gpu;
    IOAccelPhxNativeClient c;
    uint64_t epoch;
    alignas(4096) Arena storage{};
    Engine engine;
    IOMemoryDescriptor *view=nullptr;
    bool allocated=false,mapped=false,bound=false;
    unsigned calls=0,maps=0,unmaps=0,frees=0;
    explicit RingHost(PhxBringup &g):gpu(g),c(g),epoch(g.x5Epoch()),engine{g,c,storage,0}{
        c.hello=false;c.privileged=true;c.owned=true;
        assert(!x5Memory.used);
        gpu.debug=true;
    }
    ~RingHost(){
        c.retireFences(UINT64_MAX,false);
        assert(!mapped && !view);
        if(allocated){
            // Only after the test has retired all packets and released its VMID.
            assert(gpu.gpuRetired()==gpu.gSeq && c.bos[1].md->refs==1);
            c.boRelease(c.bos[1]);
        }
        assert(!x5Memory.used && !IOBufferMemoryDescriptor::external);
        gpu.debug=false;
    }
    bool connect(){return !c.hello;}
    bool matches(const uint64_t *v)const{
        return gpu.serviceID==v[X5_B_SERVICE] && gpu.parentID==v[X5_B_PARENT] &&
               gpu.x5Topology.enabled_rb_pipes_mask==v[X5_B_RB];
    }
    bool stable(uint64_t state){return gpu.startup==state && epoch==gpu.x5Epoch();}
    uint32_t call(uint32_t op,const uint64_t *in,uint32_t n,const uint8_t *p,
                  uint32_t bytes,uint64_t *out,uint32_t &count){
        return exchange(op,in,n,p,bytes,out,count,nullptr,nullptr);
    }
    uint32_t map(uint32_t handle,uint64_t &addr,uint64_t &size){
        assert(handle==1 && allocated && !mapped);
        IOOptionBits options=0;
        assert(!c.clientMemoryForType(handle,&options,&view) && view && !options);
        assert(view==c.bos[1].md && view->refs==2);
        ++maps;mapped=true;addr=uintptr_t(c.bos[1].kva);size=view->getLength();return 0;
    }
    uint32_t unmap(uint32_t handle,uint64_t addr){
        assert(handle==1 && allocated && mapped && addr==uintptr_t(&storage));
        // A lost submit reply can leave one pending user fence at CPU unmap.
        // Its descriptor is retained independently until retirement.
        assert(view && view->refs==2u+unsigned(c.pendingFences.head!=nullptr));
        view->release();view=nullptr;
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
        case X5_SEL_BINDING:return c.doX5Binding(&a);
        case X5_SEL_PROGRESS:return c.doX5Progress(&a);
        case PHXN_SEL_CTX:return c.doCtx(&a);
        case PHXN_SEL_BOCREATE:{
            assert(!allocated && !n && count==4 && bytes==sizeof(phxn_gem_create_in));
            const auto &bo=*static_cast<const phxn_gem_create_in *>(data);
            assert(bo.bo_size==sizeof(Arena) && bo.alignment==4096 && bo.domains==2 &&
                   bo.domain_flags==PHX_AMDGPU_GEM_CREATE_CPU_ACCESS_REQUIRED);
            IOBufferMemoryDescriptor::external=&storage;
            assert(!c.doBoCreate(&a));
            IOBufferMemoryDescriptor::external=nullptr;
            assert(out[0]==1 && c.bos[1].kva==reinterpret_cast<uint8_t *>(&storage));
            c.bos[1].md->phys=c.pageBase(1);
            allocated=true;
            return 0;
        }
        case PHXN_SEL_GEMVA:{
            assert(allocated && mapped && !count && !n && bytes==sizeof(phxn_gem_va));
            const auto &v=*static_cast<const phxn_gem_va *>(data);
            assert(v.handle==1 && v.map_size==sizeof(Arena) && !v.offset_in_bo);
            assert(v.va_address==lowVA || v.va_address==highVA);
            assert(v.operation==(bound?2u:1u));
            engine.base=v.va_address;
            IOLockLock(c.lock);
            const auto result=c.doGemVa(&a);
            IOLockUnlock(c.lock);
            if(result)return result;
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
            assert(!c.doBoFree(&a) && !c.findOwned(1) && !x5Memory.used);
            ++frees;allocated=false;return 0;
        default:assert(false);return 1;
        }
    }
};
}
