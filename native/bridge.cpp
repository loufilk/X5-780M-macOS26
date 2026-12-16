// SPDX-License-Identifier: MIT
// Test executable only. The mock DLL serializes callbacks under its own mutex.
#define main x5_independent_suite
#include "replay.cpp"
#undef main
#include "mes_host.hpp"
#include "boot_host.hpp"
#ifdef X5_TRANSFER_INSPECT
#include "TransferFaults.hpp"
#ifdef X5_EDGE_INSPECT
#include "EdgeFaults.hpp"
#elif defined(X5_RELAY_INSPECT)
#include "RelayPackets.hpp"
#endif
extern "C" void x5_bind_target(void *p){x5transfer::target.store(p);}
#endif

struct StandIn {
    Memory aperture;
    PhxBringup gpu{aperture};
    IOAccelPhxNativeClient client{gpu};
    uint64_t maps=0,unmaps=0,pages=0;
    void synchronize(const uint64_t *rows,unsigned count){
        using Map=IOAccelPhxNativeClient::Map;
        std::vector<Map> wanted;
        for(unsigned i=0;i<count;i++,rows+=5){
            assert(rows[0]>0 && rows[0]<PHXN_MAX_BOS && rows[1]<(1ull<<48) && rows[4]<=UINT32_MAX);
            wanted.push_back({true,uint32_t(rows[0]),rows[1],rows[2],rows[3],uint32_t(rows[4])});
        }
        for(auto &m:client.maps){
            if(!m.used)continue;
            bool keep=false;
            for(auto &w:wanted)if(w.used && m.va==w.va && m.handle==w.handle && m.size==w.size &&
                                   m.off==w.off && m.flags==w.flags){
                w.used=false;keep=true;break;
            }
            if(!keep){assert(!client.bind(m,false));++unmaps;}
        }
        for(auto &m:wanted)if(m.used){assert(!client.bind(m,true));++maps;}
    }
    void inspect(const phxn_cs_ib &ib){
        const uint64_t va=ib.va_start&kVaMask;
        for(uint64_t start=va&~4095ull;start<va+ib.ib_bytes;start+=4096){
            const auto *pte=gpu.vmPte(gpu.vm[0],start,false);
            assert(pte && (*pte&~kPtAddrMask)==kPteSysFlags);
            bool found=false;
            for(auto &m:client.maps)if(m.used && start>=m.va && start-m.va<m.size){
                assert((*pte&kPtAddrMask)==client.pageBase(m.handle)+m.off+(start-m.va));
                assert(m.flags&PHX_AMDGPU_VM_PAGE_EXECUTABLE);
                found=true;break;
            }
            assert(found);++pages;
        }
    }
    ~StandIn(){
        synchronize(nullptr,0);
        uint32_t result=0;
        for(unsigned id=1;id<=PHXN_MAX_CTX;++id)
            if(client.ctx[id])assert(!client.context(PHX_AMDGPU_CTX_OP_FREE_CTX,id,result));
        assert(maps && maps==unmaps && gpu.vmidFree(1,client.lastSeq));
        fprintf(stderr,"X5 page walk %llu maps %llu unmaps %llu IB pages\\n",
                (unsigned long long)maps,(unsigned long long)unmaps,(unsigned long long)pages);
    }
    StandIn(){
        startVerified(gpu);
        MesHost host(gpu);
        assert(!startMes(host));
        host.verify();
        fprintf(stderr,"X5 kernel startup %u dwords %u uploads %u registers\n",
                host.writes,host.bursts,host.registers);
        assert(gpu.gpuReady() && gpu.gSeq==0 && gpu.vmidAlloc()==1);
    }
};
static StandIn &standIn(){static StandIn s;return s;}

extern "C" __declspec(dllexport)
#ifdef X5_TRANSFER_INSPECT
uint64_t x5_submit_views_v1(const void *data,size_t len,const uint64_t *rows,unsigned count,
                           uint8_t *memory,uint64_t size,uint64_t prior,uint8_t *const *views){
#else
uint64_t x5_submit_host(const void *data,size_t len,const uint64_t *rows,unsigned count,
                        uint8_t *memory,uint64_t size,uint64_t prior){
#endif
    if(!data || len<sizeof(phxn_cs_in)+sizeof(phxn_cs_ib) || !rows || count>kMaxMaps)return 0;
    auto &s=standIn();
    auto &g=s.gpu;
    auto &c=s.client;
    if(prior!=g.gSeq || c.emitted!=prior)return 0;
    phxn_cs_in h{};
    memcpy(&h,data,sizeof h);
    if(!h.ctx_id || h.ctx_id>PHXN_MAX_CTX)return 0;
    if(!c.ctx[h.ctx_id]){
        // The ICD fixture emits sequential context IDs. Reproduce that
        // allocation with the actual user-client method, including gaps.
        uint32_t id=0;
        do{
            if(c.context(PHX_AMDGPU_CTX_OP_ALLOC_CTX,0,id)!=kIOReturnSuccess || !id || id>h.ctx_id)
                return 0;
        }while(id!=h.ctx_id);
    }
    s.synchronize(rows,count);
    c.fenceHandle=h.fence_handle;
    c.fence.kva=memory;
    c.fence.size=size;
    phxn_cs_ib ib{};
    memcpy(&ib,static_cast<const uint8_t *>(data)+sizeof h,sizeof ib);
    bool gfx=ib.ip_type==PHX_AMDGPU_HW_IP_GFX;
    auto &q=g.gq[gfx];
    auto start=q.wptr;
    uint64_t seq=0,out[3]{};
    uint64_t before[X5_PROGRESS_LEN]{},pending[X5_PROGRESS_LEN]{},after[X5_PROGRESS_LEN]{};
    assert(!c.progress(before) && before[X5_P_SUBMIT]==prior && before[X5_P_RETIRED]==prior);
    auto r=c.submit(data,len,seq);
    if(r!=kIOReturnSuccess){
        fprintf(stderr,"X5 replay rejected request %d\n",int(r));
        return 0;
    }
    assert(seq==prior+1 && q.wptr==start+h.num_ibs*4+8+(gfx?0:8));
    // Compare ring IB descriptors directly with the unmodified client input.
    uint64_t pos=start+(gfx?0:8);
    auto next=[&](){return s.aperture.at(q.ringOff+4*(pos++%q.ringDw));};
    for(unsigned i=0;i<h.num_ibs;i++){
        phxn_cs_ib src{};
        memcpy(&src,static_cast<const uint8_t *>(data)+sizeof h+i*sizeof src,sizeof src);
        s.inspect(src);
        assert(next()==0xc0023f00 && next()==uint32_t(src.va_start) && next()==uint32_t(src.va_start>>32));
        assert(next()==((src.ib_bytes/4)|(gfx?0x08000000u:0x08800000u)));
    }
    assert(next()==0xc0064900 && next()==0x06603514 && next()==0x40000000);
    assert(next()==uint32_t(g.fbMcBase+q.fenceOff) && next()==uint32_t((g.fbMcBase+q.fenceOff)>>32));
    assert(next()==uint32_t(seq) && next()==uint32_t(seq>>32) && next()==0 && pos==q.wptr);
    assert(read64(g.db,q.dbByte)==q.wptr && read64(s.aperture,q.wbOff+16)==q.wptr);
    assert(c.wait(seq,out)==kIOReturnSuccess && out[0]==1 && out[1]==prior && out[2]==seq);
    assert(!c.progress(pending) && x5_progress_follows(before,pending));
    assert(pending[X5_P_SUBMIT]==seq && pending[X5_P_RETIRED]==prior);
    assert(!x5_progress_proves(before,pending,gfx?2:1));
#ifdef X5_TRANSFER_INSPECT
    phxn_cs_ib pair[2]{};
    if(h.num_ibs!=2 || len<sizeof h+sizeof pair)return 0;
    memcpy(pair,static_cast<const uint8_t *>(data)+sizeof h,sizeof pair);
#ifdef X5_EDGE_INSPECT
    edgepackets::Work work;
    const x5transfer::Views source{rows,count,views};
    if(!work.check(source,pair,gfx,prior))return 0;
    fprintf(stderr,"X5 edge rejected %u\n",edgepackets::faults(source,work,unsigned(prior)));
    fprintf(stderr,"X5 edge program bindings %u\n",work.codeCount);
    fprintf(stderr,"X5 edge decoded %u launches %u positions\n",work.launches,work.positions);
    fprintf(stderr,"X5 checked edge IB %u bytes\n",work.bytes);
#elif defined(X5_RELAY_INSPECT)
    const x5transfer::Views source{rows,count,views};
    relaypackets::Plan plan;
    if(!plan.check(source,pair,gfx,prior))return 0;
    fprintf(stderr,"X5 relay bindings %u rejected %u\n",plan.bindings,relaypackets::failures(source,plan));
#else
    x5transfer::Plan plan;
    if(!plan.parse({rows,count,views},pair,gfx,prior&1))return 0;
    fprintf(stderr,"X5 pinned grids %u\n",plan.count);
#ifdef X5_TRANSFER_MODEL
    if(prior<2)fprintf(stderr,"X5 rejected transfer variants %u\n",
        x5transfer::faults({rows,count,views},pair,gfx,prior&1,plan));
    if(!plan.apply(prior&1))return 0;
#endif
#endif
#endif
    complete(g,gfx,seq);
    assert(c.wait(seq,out)==kIOReturnSuccess && !out[0] && out[1]==seq && out[2]==seq);
    assert(!c.pendingFences.head && c.mem.refs==1);
    assert(!c.progress(after) && x5_progress_follows(pending,after));
    assert(x5_progress_proves(before,after,gfx?2:1));
    assert(!x5_progress_proves(before,after,gfx?1:2));
    assert(after[X5_P_RETIRED]==seq && after[X5_P_EPOCH]==g.x5Epoch());
    if(memory){
        uint64_t userSeq=0;
        memcpy(&userSeq,memory+h.fence_offset,8);
        assert(userSeq==seq);
    }
    c.fence.kva=nullptr;
    fprintf(stderr,"X5 replay submit %llu engine %u ibs %u fence %u\n",
            (unsigned long long)seq,unsigned(!gfx),h.num_ibs,unsigned(memory!=nullptr));
    return seq;
}

extern "C" __declspec(dllexport)
int x5_wait_host(uint64_t target,uint64_t issued,uint64_t *out){
    auto &s=standIn();
    if(!out || issued!=s.client.emitted || target>issued || s.client.wait(target,out)!=kIOReturnSuccess)
        return 0;
    if(out[0] || out[1]!=issued || out[2]!=issued)return 0;
    fprintf(stderr,"X5 replay waited %llu of %llu\n",(unsigned long long)target,(unsigned long long)issued);
    return 1;
}
