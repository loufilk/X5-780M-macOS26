// SPDX-License-Identifier: MIT
#define main x5_independent_suite
#include "replay.cpp"
#undef main
#include "mes_host.hpp"
#include "boot_host.hpp"
#include "wake_replay.hpp"
int main(int argc,char **argv){
    Memory aperture;
    PhxBringup g(aperture);
    if(argc==2 && !strcmp(argv[1],"--wake")){wakeReplay(g);return 0;}
    if(argc==3 && !strcmp(argv[1],"--drain")){drainReplay(g,unsigned(atoi(argv[2])));return 0;}
    startVerified(g);
    MesHost test(g);
    {
        uint32_t buf[256]{};
        uint64_t in[2]{g.fbAperLen-1024,256};
        size_t size=1024;
        // Test aperture bounds using the backed portion for actual reads.
        const auto saved=g.fbAperLen;
        g.fbAperLen=X5_GART_PT+1024;
        in[0]=X5_GART_PT;
        assert(!test.readVram(in,2,buf,&size));
        in[0]+=4;
        assert(test.readVram(in,2,buf,&size)==kIOReturnBadArgument);
        in[0]-=4;++in[1];size+=4;
        assert(test.readVram(in,2,buf,&size)==kIOReturnBadArgument);
        --in[1];
        assert(test.readVram(in,2,buf,&size)==kIOReturnBadArgument);
        g.fbAperLen=saved;
    }
    test.fault=argc<2?0:unsigned(atoi(argv[1]));
    assert(test.fault<=101);
    if(test.fault>=84){
        unsigned target=(test.fault-84)%6;
        assert(startMes(test)==4 && test.closed==1 && !g.gpuReady());
        assert(test.timeChecks==3*target+((test.fault-84)/6==1?2:3));
        assert(test.packets==target+1-(target>=3)-(target==5));
        assert(test.probes==unsigned(target>=3)+unsigned(target==5) && test.adoptions==(target>3));
        assert(g.x5Mes.state()==X5_INTERRUPTED);
        puts("MES failure contained at elapsed time boundary");
        return 0;
    }
    if(test.fault>=76){
        const auto index=test.fault%2;
        assert(startMes(test)==4 && test.closed==1 && !g.gpuReady());
        assert(test.packets==3+index && test.probes==1+index && test.adoptions==index);
        unsigned n=test.fault<80?test.proofSamples:test.scratchSamples;
        assert(n==(test.fault%4<2?50u:2u));
        assert(g.x5Mes.state()==X5_INTERRUPTED);
        puts("MES failure contained during queue verification");
        return 0;
    }
    if(test.fault>=64){
        assert(startMes(test)==4 && test.closed==1 && !g.gpuReady());
        assert(test.packets==(test.fault-64)%4+1 && test.adoptions==(test.packets==4));
        assert(test.fenceSamples==(test.fault<68?400u:test.fault<72?2u:1u));
        assert(test.statusSamples==(test.fault<68?400u:2u));
        assert(g.x5Mes.state()==X5_INTERRUPTED);
        puts("MES failure contained during scheduler acknowledgment");
        return 0;
    }
    if(test.fault>=52){
        assert(startMes(test)==4 && test.closed==1 && !g.gpuReady());
        assert(!test.packets && !test.adoptions && !test.probes && g.x5Mes.state()==X5_INTERRUPTED);
        puts("MES failure contained before scheduler launch");
        return 0;
    }
    if(test.fault==51){
        assert(startMes(test)==8 && test.closed==1 && g.gpuReady());
        assert(test.adoptions==2 && g.mesProperty==X5_COMPLETE);
        puts("MES failure contained after close failure");
        return 0;
    }
    if(test.fault>=49){
        assert(startMes(test)==7 && test.closed==1 && g.gpuReady());
        assert(test.adoptions==2 && g.mesProperty==X5_COMPLETE);
        puts("MES failure contained after registry drift");
        return 0;
    }
    if(test.fault>=47){
        assert(startMes(test)==1 && test.closed==1 && !test.registers && !test.packets);
        assert(!g.gpuReady() && g.x5Mes.state()==X5_IDLE);
        puts("MES failure contained before reservation");
        return 0;
    }
    if(test.fault>=37){
        const auto before=test.vramReads;
        assert(startMes(test)==1 && !test.closed && !g.gpuReady());
        assert(!test.registers && !test.packets && !test.writes && test.vramReads==before);
        puts("MES failure contained at service discovery");
        return 0;
    }
    if(test.fault>=33){
        assert(startMes(test)==4 && test.closed==1 && !g.gpuReady());
        assert(test.probes==(test.fault-33)%2 && test.adoptions==test.probes);
        assert(g.x5Mes.state()==X5_INTERRUPTED);
        puts("MES failure contained before stale queue proof");
        return 0;
    }
    if(test.fault>=23){
        assert(startMes(test)==2 && test.closed==1 && !test.packets);
        assert(test.tableReads==264 && !g.gpuReady() && !test.regs.at(0xc807*4));
        puts("MES failure contained at VMID0 registers");
        return 0;
    }
    if(test.fault>=17){
        assert(startMes(test)==2 && test.closed==1);
        assert(!test.registers && !test.packets && !g.gpuReady());
        assert(g.x5Mes.state()==X5_INTERRUPTED);
        puts("MES failure contained at table verification");
        return 0;
    }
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
    assert(test.invalidSignals==1158 && g.x5Mes.schedule.signals==6);
    fprintf(stderr,"1158 invalid or repeated startup doorbells rejected\n");
    assert(test.invalidProbes==1090 && g.x5Mes.schedule.published==3);
    fprintf(stderr,"1090 incorrect queue probe publications rejected\n");
    assert(test.timeChecks==18 && test.invalidClears==768);
    fprintf(stderr,"768 premature or incoherent status clears rejected\n");
    assert(g.x5Mes.schedule.stage==17 && test.invalidFrames==16920);
    fprintf(stderr,"16920 invalid scheduler inputs and publication races rejected\n");
    assert(g.vmidAlloc()==1);
    submission(g);
    assert(test.writes==77724 && test.bursts>256 && test.bursts<600);
    printf("MES verified %u words, %u uploads, 32768 PTEs, 4 packets, 2 queues\n",test.writes,test.bursts);
}
