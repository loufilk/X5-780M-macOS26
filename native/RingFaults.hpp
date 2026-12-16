#pragma once
namespace lab {
// Interrupt the direct caller before dispatch or deliver the response with a
// corrupt length. The latter case can have real side effects in the model.
struct Interrupted : RingHost {
    using RingHost::RingHost;
    unsigned stop{},mode{},issued{};
    uint32_t call(uint32_t op,const uint64_t *in,uint32_t n,const uint8_t *data,
                  uint32_t bytes,uint64_t *out,uint32_t &count){
        return exchange(op,in,n,data,bytes,out,count,nullptr,nullptr);
    }
    uint32_t exchange(uint32_t op,const uint64_t *in,uint32_t n,const void *data,
                      size_t bytes,uint64_t *out,uint32_t &count,void *dest,size_t *size){
        bool fail=(++issued==stop);
        if(fail && !mode)return 0x321;
        const auto kr=RingHost::exchange(op,in,n,data,bytes,out,count,dest,size);
        if(fail){
            if(size)*size^=4;
            else count^=1;
        }
        return kr;
    }
};
static void interrupted(PhxBringup &g,unsigned total){
    for(unsigned mode=0;mode<2;++mode){
        for(unsigned stop=1;stop<=total;stop++){
            assert(g.vmidAlloc()==1);
            Interrupted port(g);
            port.mode=mode;port.stop=stop;
            {
                Direct driver(port);
                assert(!driver.run(2));
                assert(port.issued==stop && (mode || port.calls==stop-1));
            }
            assert(!port.mapped && port.maps==port.unmaps);
            // Simulate the kernel's deferred close only once every GPU
            // descriptor posted by this fixture has retired.
            assert(g.gpuRetired()==g.gSeq && g.vmidFree(1,g.gSeq));
        }
    }
    printf("Direct client stopped at all %u dispatch and reply-size failures\n",total*2);
}
}

namespace lab {
struct Anomaly : RingHost {
    using RingHost::RingHost;
    unsigned fault{};
    uint32_t map(uint32_t h,uint64_t &addr,uint64_t &bytes){
        if(fault==1)return 1;
        auto code=RingHost::map(h,addr,bytes);
        if(fault==2)bytes-=4096;
        return code;
    }
    uint32_t unmap(uint32_t h,uint64_t address){
        auto code=RingHost::unmap(h,address);
        return fault==3?1:code;
    }
    uint32_t exchange(uint32_t op,const uint64_t *in,uint32_t n,const void *data,
                      size_t bytes,uint64_t *out,uint32_t &count,void *dest,size_t *size){
        const auto kr=RingHost::exchange(op,in,n,data,bytes,out,count,dest,size);
        if(op==X5_SEL_BINDING && fault>=21 && engine.submitted==((fault-21)/X5_BIND_LEN)*4)
            out[(fault-21)%X5_BIND_LEN]^=1;
        if(op==PHXN_SEL_BOCREATE){
            if(fault==4)out[0]=0;
            if(fault==5)out[1]+=4096;
            if(fault==6)out[2]=4;
            if(fault==7)out[3]=0;
        }
        if(op==PHXN_SEL_SUBMIT){
            if(fault==8)*out=0;
            if(fault==9)*out=UINT64_MAX;
        }
        if(op==PHXN_SEL_WAITSEQ){
            if(fault==10)out[0]=1;
            if(fault==11)out[1]--;
            if(fault==12)out[2]++;
            if(fault==13)storage.w[words-1]^=1;
            if(fault==14)storage.w[input]^=1;
            if(fault==15)storage.w[fence+1]^=1;
            if(fault==16 && engine.submitted==2)storage.w[output]^=1;
        }
        if(op==X5_SEL_PROGRESS && engine.submitted){
            if(fault==17)out[X5_P_EPOCH]++;
            if(fault==18)out[X5_P_LIVE]=0;
            if(fault==19)out[X5_P_RETIRED]--;
            if(fault==20)out[X5_P_GFX]++;
        }
        return kr;
    }
};
static void anomalies(PhxBringup &g){
    for(unsigned fault=1;fault<=53;++fault){
        assert(g.vmidAlloc()==1);
        Anomaly port(g);
        port.fault=fault;
        {
            Direct driver(port);
            assert(!driver.run(2));
            if(fault>=13 && fault<=16)assert(driver.trace.mismatch<words);
        }
        assert(port.maps==port.unmaps && !port.frees);
        assert(port.engine.submitted==(fault>=21?((fault-21)/X5_BIND_LEN)*4:fault==3?8u:fault<=7?0u:fault==16?2u:1u));
        assert(g.gpuRetired()==g.gSeq && g.vmidFree(1,g.gSeq));
    }
    puts("53 malformed allocations, maps, waits, bindings, epochs and readbacks rejected");
}
}
