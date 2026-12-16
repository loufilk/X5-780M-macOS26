// SPDX-License-Identifier: MIT
#define main x5_independent_suite
#include "replay.cpp"
#undef main
#include "mes_host.hpp"
int main(int argc,char **argv){
    Memory aperture;
    Inputs input;
    readInputs(input);
    PhxBringup g(aperture);
    assert(boot(g,input,false)==kIOReturnSuccess);
    MesHost test(g);
    test.fault=argc<2?0:unsigned(atoi(argv[1]));
    assert(test.fault<=16);
    if(test.fault){
        unsigned f=test.fault;
        assert(startMes(test)==(f<=2?1:f<=4?int(f-1):4));
        unsigned count=f<=4?0:f<=12?(f-5)%4+1:4-(f%2);
        assert(test.closed==1 && !g.gpuReady() && test.packets==count);
        assert(g.x5Mes.state()==(f<=2?X5_IDLE:X5_INTERRUPTED));
        assert(test.adoptions==unsigned(f==8 || f==12 || f==14 || f==16));
        if(f<=2)assert(!test.writes);
        else{
            uint64_t state[X5_MES_WORDS]{};
            assert(g.mesState(&g,1,state)!=kIOReturnSuccess);
        }
        puts("MES failure contained");
        return 0;
    }
    assert(startMes(test)==0);
    test.verify();
    assert(g.vmidAlloc()==1);
    submission(g);
    assert(test.writes==77731 && test.bursts>256 && test.bursts<600);
    printf("MES verified %u words, %u uploads, 32768 PTEs, 4 packets, 2 queues\n",test.writes,test.bursts);
}
