#define main x5_memory_suite
#include "replay.cpp"
#undef main
#include "boot_host.hpp"
#include "mes_host.hpp"
#include "RingTrial.hpp"
namespace lab {
using namespace x5ring;
struct Engine {
    PhxBringup &gpu;
    IOAccelPhxNativeClient &client;
    Arena &a;
    uint64_t base;
    unsigned submitted=0;
    bool progress(uint64_t *v){return !client.progress(v);}
    bool wait(uint64_t ticket,uint64_t *v){return !client.wait(ticket,v);}
    unsigned index(uint64_t address){
        assert(address>=base && !(address&3) && address-base<sizeof(a));
        const auto normalized=address&kVaMask;
        const auto *entry=gpu.vmPte(gpu.vm[0],normalized,false);
        const auto offset=address-base;
        assert(entry && (*entry&kPtAddrMask)==client.pageBase(1)+(offset&~4095ull));
        assert((*entry&~kPtAddrMask)==kPteSysFlags);
        return unsigned(offset/4);
    }
    static uint64_t join(const uint32_t *dw){return dw[0]|(uint64_t(dw[1])<<32);}
    bool submit(const Request &r,uint64_t &ticket){
        const bool gfx=r.ib.ip_type==PHX_AMDGPU_HW_IP_GFX;
        auto &q=gpu.gq[gfx];
        const auto start=q.wptr;
        if(client.submit(&r,sizeof r,ticket))return false;
        ++submitted;
        uint64_t pos=start+(gfx?0:8);
        auto next=[&](){return gpu.fbAper->at(q.ringOff+4*(pos++%q.ringDw));};
        assert(next()==0xc0023f00);
        uint64_t addr=next();
        addr|=uint64_t(next())<<32;
        assert(index(addr)==0 && addr==r.ib.va_start);
        unsigned control=next();
        assert((control&0xfff00000)==(gfx?0x08000000:0x08800000));
        assert((control&0xfffff)*4==r.ib.ib_bytes);
        assert(next()==0xc0064900 && next()==0x06603514 && next()==0x40000000);
        assert(next()==uint32_t(gpu.fbMcBase+q.fenceOff) && next()==uint32_t((gpu.fbMcBase+q.fenceOff)>>32));
        assert(next()==uint32_t(ticket) && next()==uint32_t(ticket>>32) && next()==0 && q.wptr==pos);
        assert(read64(gpu.db,q.dbByte)==pos && read64(*gpu.fbAper,q.wbOff+16)==pos);
        if(r.ib.ib_bytes==256){
            assert(a.w[0]==0xc03e3700 && a.w[1]==0x100500);
            const auto to=join(a.w+2);
            assert(index(to)==input);
            for(unsigned i=0;i<60;++i)a.w[index(to+4*i)]=a.w[4+i];
        }else{
            assert(r.ib.ib_bytes==768);
            for(unsigned i=0;i<32;++i){
                const auto *p=a.w+6*i;
                assert(p[0]==0xc0044000 && p[1]==0x100502);
                const auto src=index(join(p+2)),dst=index(join(p+4));
                assert(src==input+31-i && dst==output+i);
                a.w[dst]=a.w[src];
            }
        }
        complete(gpu,gfx,ticket);
        return true;
    }
};
}
#include "RingDirect.hpp"
#include "RingHost.hpp"
#ifndef X5_WIRE
#include "RingFaults.hpp"
#include "bo_replay.hpp"
int main(){
    using namespace x5ring;
    Memory aperture;
    PhxBringup g(aperture);
    startVerified(g);
    MesHost host(g);
    assert(!startMes(host));
    host.verify();
    lab::allocations(g);
    assert(g.vmidAlloc()==1);
    IOAccelPhxNativeClient c(g);
    uint32_t id=0;
    assert(!c.context(PHX_AMDGPU_CTX_OP_ALLOC_CTX,0,id) && id==1);
    Arena arena{};
    c.fenceHandle=1;
    c.fence.kva=reinterpret_cast<uint8_t *>(&arena);
    c.fence.size=sizeof(arena);
    Trace trace{g.x5Epoch()};
    for(unsigned high=0; high<2; ++high){
        const auto base=high?highVA:lowVA;
        IOAccelPhxNativeClient::Map map{true,1,base&kVaMask,sizeof(arena),0,15};
        assert(!c.bind(map,true));
        lab::Engine engine{g,c,arena,base};
        for(unsigned i=0;i<65;++i){
            assert(pair(engine,arena,1,1,{mix(197,i+65*high),bool(high)},bool(i%2),trace));
            assert(!c.pendingFences.head && c.mem.refs==1 && trace.last==g.gSeq);
        }
        assert(engine.submitted==130 && !c.bind(map,false));
    }
    assert(!c.context(PHX_AMDGPU_CTX_OP_FREE_CTX,1,id) && g.vmidFree(1,g.gSeq));
    assert(trace.passed==260 && trace.submits==trace.waits && trace.graphics==130 && trace.compute==130);
    unsigned shortCalls=0;
    for(unsigned rounds:{2u,65u}){
        assert(g.vmidAlloc()==1);
        lab::RingHost transport(g);
        Direct driver(transport);
        assert(driver.run(rounds));
        if(rounds==2)shortCalls=transport.calls;
        assert(transport.maps==1 && transport.unmaps==1 && transport.frees==1);
        assert(!transport.allocated && !transport.bound && !transport.mapped);
        assert(driver.trace.passed==rounds*4 && transport.engine.submitted==rounds*4);
        assert(!transport.c.ctx[1] && g.vmidFree(1,g.gSeq));
    }
    assert(shortCalls==39);
    lab::interrupted(g,shortCalls);
    lab::anomalies(g);
    puts("Both direct client modes checked with one map, one unmap and one release each");
    printf("Host PM4 interpreter checked %u direct submissions, %u dwords, no GPU execution\n",
           trace.passed,trace.passed*words);
}
#endif
