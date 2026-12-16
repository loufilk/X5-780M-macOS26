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
