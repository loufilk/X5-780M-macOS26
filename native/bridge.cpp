// SPDX-License-Identifier: MIT
// Test executable only. The mock DLL serializes callbacks under its own mutex.
#define main x5_independent_suite
#include "replay.cpp"
#undef main
#include "mes_host.hpp"

struct StandIn {
    Memory aperture;
    PhxBringup gpu{aperture};
    IOAccelPhxNativeClient client{gpu};
    StandIn(){
        Inputs input;
        readInputs(input);
        assert(boot(gpu,input,false)==kIOReturnSuccess);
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
uint64_t x5_submit_host(const void *data,size_t len,const uint64_t *rows,unsigned count,
                        uint8_t *memory,uint64_t size,uint64_t prior){
    if(!data || len<sizeof(phxn_cs_in)+sizeof(phxn_cs_ib) || !rows || count>kMaxMaps)return 0;
    auto &s=standIn();
    auto &g=s.gpu;
    auto &c=s.client;
    if(prior!=g.gSeq || c.emitted!=prior)return 0;
    phxn_cs_in h{};
    memcpy(&h,data,sizeof h);
    if(!h.ctx_id || h.ctx_id>PHXN_MAX_CTX)return 0;
    c.ctx[h.ctx_id]=true;
    for(auto &m:c.maps)m={};
    for(unsigned i=0;i<count;i++,rows+=5){
        c.maps[i]={true,uint32_t(rows[0]),rows[1],rows[2],rows[3],uint32_t(rows[4])};
    }
    c.fenceHandle=h.fence_handle;
    c.fence.kva=memory;
    c.fence.size=size;
    phxn_cs_ib ib{};
    memcpy(&ib,static_cast<const uint8_t *>(data)+sizeof h,sizeof ib);
    bool gfx=ib.ip_type==PHX_AMDGPU_HW_IP_GFX;
    auto &q=g.gq[gfx];
    auto start=q.wptr;
    uint64_t seq=0,out[3]{};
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
        assert(next()==0xc0023f00 && next()==uint32_t(src.va_start) && next()==uint32_t(src.va_start>>32));
        assert(next()==((src.ib_bytes/4)|(gfx?0x08000000u:0x08800000u)));
    }
    assert(next()==0xc0064900 && next()==0x06603514 && next()==0x40000000);
    assert(next()==uint32_t(g.fbMcBase+q.fenceOff) && next()==uint32_t((g.fbMcBase+q.fenceOff)>>32));
    assert(next()==uint32_t(seq) && next()==uint32_t(seq>>32) && next()==0 && pos==q.wptr);
    assert(read64(g.db,q.dbByte)==q.wptr && read64(s.aperture,q.wbOff+16)==q.wptr);
    assert(c.wait(seq,out)==kIOReturnSuccess && out[0]==1 && out[1]==prior && out[2]==seq);
    complete(g,gfx,seq);
    assert(c.wait(seq,out)==kIOReturnSuccess && !out[0] && out[1]==seq && out[2]==seq);
    assert(!c.pendingFences.head && c.mem.refs==1);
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
