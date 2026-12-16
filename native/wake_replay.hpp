// SPDX-License-Identifier: MIT
// One service, one backing store. Do not erase queue memory or driver state
// between starts. Only the host-side PSP responder counts are per run.
static void wakeReplay(PhxBringup &g){
    ImageSet set;
    readVerified(set);
    const uint64_t va=0x20000;
    const uint32_t dw=4;
    for(unsigned cycle=0;cycle<4;cycle++){
        const uint64_t epoch=cycle+1,base=g.gSeq;
        assert(g.x5Live(epoch) && g.publishedEpoch==epoch && !g.gpuReady());
        assert(g.registryOnline && !g.queuePublished && g.hangCall && !g.isSleeping);
        assert(!g.x5Queues.bits() && !g.ringMc && !g.fenceCounter);
        g.posted=g.flushes=0;
        startVerified(g,set);
        assert(g.posted==20 && g.fenceCounter==20);
        MesHost host(g);
        const int rc=startMes(host);
        if(rc)fprintf(stderr,"generation %u, scheduler returned %d with %u words, %u queues, %u packets\n",
                      cycle+1,rc,host.writes,host.adoptions,host.packets);
        assert(!rc);
        host.verify();
        assert(g.queuePublished && g.gpuReady() && host.writes==77724);
        assert(g.vmidAlloc()==1);
        for(unsigned q=0;q<2;q++){
            assert(g.rawFence(g.gq[q])==base && g.x5Last[q]==base);
            const auto seq=post(g,q,&va,&dw,1);
            assert(seq==base+1+q);
            complete(g,q,seq);
        }
        assert(g.gpuRetired()==base+2);
        assert(!g.setPowerState(0,g.pci));
        assert(g.isSleeping && !g.queuePublished && !g.registryOnline && !g.hangCall);
        assert(!g.gpuReady() && !g.drainFailed && !g.waiting && !g.x5Live(epoch));
        assert(!g.ringMc && !g.x5Mask() && !g.gq[0].ready && !g.gq[1].ready);
        assert(!g.x5Fw.state() && !g.x5Mes.state() && !g.x5Start.ready());
        assert(!g.setPowerState(1,g.pci) && g.x5Live(epoch+1));
        assert(!g.heldWake && g.x5Epoch()==g.publishedEpoch && g.gSeq==base+2);
        assert(g.vmidFree(1,base+2));
    }
    puts("Four firmware and scheduler generations, eight queue submissions, hardware=false");
}
