// SPDX-License-Identifier: MIT
// One service, one backing store. Do not erase queue memory or driver state
// between starts. Only the host-side PSP responder counts are per run.
static void wakeReplay(PhxBringup &g){
    ImageSet set;
    readVerified(set);
    const uint64_t va=0x20000;
    const uint32_t dw=4;
    // Cross the 32-bit fence boundary between two queue adoptions.
    g.gSeq=UINT32_MAX-2ull;
    IOAccelPhxNativeClient first(g);
    first.hello=false;first.x5Opened=0;
    uint64_t sentinel[X5_PROGRESS_LEN]{};
    uint64_t request[]={PHXN_ABI_VERSION,0};
    IOExternalMethodArguments hello{};
    hello.scalarInput=request;hello.scalarInputCount=2;
    hello.scalarOutput=sentinel;hello.scalarOutputCount=4;
    uint64_t pair[]={131,1};
    IOExternalMethodArguments mark{};
    mark.scalarInput=pair;mark.scalarInputCount=2;
    mark.scalarOutput=sentinel;mark.scalarOutputCount=1;
    unsigned refused=0,staleMarks=0;
    assert(first.route(PHXN_SEL_SURF_GPU_MARK,mark)==kIOReturnNotReady && !first.marks);
    auto stale=[&]{
        const auto retired=g.gSeq;
        const auto flush=g.flushes;
        uint32_t id=91;
        for(auto &v:sentinel)v=0xcab4;
        assert(first.route(PHXN_SEL_HELLO,hello)==kIOReturnNotReady);
        assert(first.progress(sentinel)==kIOReturnNotReady);
        assert(first.wait(0,sentinel)==kIOReturnNotReady);
        assert(first.context(PHX_AMDGPU_CTX_OP_ALLOC_CTX,0,id)==kIOReturnNotReady && id==91);
        assert(first.submit(nullptr,0,sentinel[0])==kIOReturnNotReady);
        for(auto n:sentinel)assert(n==0xcab4);
        assert(first.x5Opened==1 && g.flushes==flush && g.gSeq==retired);
        for(auto pending:{0,1}){
            pair[1]=pending;
            assert(first.route(PHXN_SEL_SURF_GPU_MARK,mark)==kIOReturnNotReady);
            assert(sentinel[0]==0xcab4 && first.marks==2);
            ++staleMarks;
        }
        refused+=5;
    };
    for(unsigned cycle=0;cycle<4;cycle++){
        const uint64_t epoch=cycle+1,base=g.gSeq;
        assert(g.x5Live(epoch) && g.publishedEpoch==epoch && !g.gpuReady());
        assert(g.registryOnline && !g.queuePublished && g.hangCall && !g.isSleeping);
        assert(!g.x5Queues.bits() && !g.ringMc && !g.fenceCounter);
        if(cycle)stale();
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
        if(!cycle){
            assert(first.route(PHXN_SEL_SURF_GPU_MARK,mark)==kIOReturnNotReady && !first.marks);
            assert(!first.route(PHXN_SEL_HELLO,hello) && first.x5Opened==1);
            for(auto pending:{1,0}){
                pair[1]=pending;
                IOLockLock(first.lock);
                assert(!first.externalMethod(PHXN_SEL_SURF_GPU_MARK,&mark,nullptr,nullptr,nullptr));
                IOLockUnlock(first.lock);
            }
            assert(first.marks==2 && !first.owner->lifecycle.held);
            g.vmFaulted=true;
            assert(first.route(PHXN_SEL_SURF_GPU_MARK,mark)==kIOReturnNotReady && first.marks==2);
            g.vmFaulted=false;
        }else stale();
        IOAccelPhxNativeClient current(g);
        assert(!current.progress(sentinel) && sentinel[X5_P_EPOCH]==epoch && !sentinel[X5_P_SUBMIT]);
        assert(g.vmidAlloc()==1);
        for(unsigned q=0;q<2;q++){
            assert(g.rawFence(g.gq[q])==base && g.x5Last[q]==base);
            const auto seq=post(g,q,&va,&dw,1);
            assert(seq==base+1+q);
            complete(g,q,seq);
        }
        assert(g.gpuRetired()==base+2);
        assert(!g.setPowerState(0,g.pci));
        stale();
        assert(g.isSleeping && !g.queuePublished && !g.registryOnline && !g.hangCall);
        assert(!g.gpuReady() && !g.drainFailed && !g.waiting && !g.x5Live(epoch));
        assert(!g.ringMc && !g.x5Mask() && !g.gq[0].ready && !g.gq[1].ready);
        assert(!g.x5Fw.state() && !g.x5Mes.state() && !g.x5Start.ready());
        assert(!g.setPowerState(1,g.pci) && g.x5Live(epoch+1));
        assert(!g.heldWake && g.x5Epoch()==g.publishedEpoch && g.gSeq==base+2);
        stale();
        assert(g.vmidFree(1,base+2));
    }
    assert(staleMarks==28);
    fprintf(stderr,"28 stale surface marks blocked, two lock-independent marks delivered\n");
    assert(refused==70 && g.gSeq==UINT32_MAX+6ull);
    fprintf(stderr,"70 stale operations rejected across 32-bit fence rollover\n");
    puts("Four firmware and scheduler generations, eight queue submissions, hardware=false");
}

static void drainReplay(PhxBringup &g,unsigned test){
    assert(test>=1 && test<=7);
    startVerified(g);
    MesHost host(g);
    assert(!startMes(host));host.verify();
    assert(g.vmidAlloc()==1);
    const uint64_t va=0x20000;
    const uint32_t dw=4;
    const bool delayed=test>=4,success=delayed && test<6;
    const auto mask=delayed?1u<<(test%2):test;
    for(unsigned q=0;q<2;++q){
        auto seq=post(g,q,&va,&dw,1);
        if(!(mask&(1u<<q)))complete(g,q,seq);
        else if(delayed){
            onDelay=&g.fbAper->at(g.gq[q].fenceOff);
            delayedSeq=seq;
            preempt=success?18999999:19000000;
        }
    }
    const auto start=fakeTime,ring=g.ringMc;
    const auto vm=g.hwv[0].binding;
    assert(!g.setPowerState(0,g.pci) && !onDelay);
    assert(fakeTime-start==(success?19999999:20000000));
    assert(g.waiting==(success?0u:mask) && g.drainFailed!=success && !g.queuePublished);
    assert(!g.setPowerState(1,g.pci) && !g.gpuReady());
    if(success){
        assert(g.x5Live(2) && !g.isSleeping && g.vmHealthy() && !g.ringMc);
        assert(g.hwv[0].binding==vm+1 && g.vmidFree(1,2));
    }else{
        assert(!g.x5Epoch() && g.isSleeping && !g.vmHealthy() && g.ringMc==ring);
        assert(!g.vmidFree(1,2) && g.hwv[0].binding==vm);
        for(auto &q:g.gq)assert(q.ready && q.tail==1);
    }
    printf("Queue drain %u pending %u online %u\n",test,g.waiting,unsigned(g.registryOnline));
}
