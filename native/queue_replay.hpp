// SPDX-License-Identifier: MIT
// Simulated MES proof. No hardware mapping or MMIO in the replay.
static void adopt(PhxBringup &g,unsigned which,bool noCsb=false){
    const uint64_t test[2][6]={{0x2540000,1024,0x2541000,24,8,0x2550000},
                              {0x2570000,2048,0x2574000,0x458,noCsb?8u:968u,0x2580001}};
    const auto *desc=test[which];
    auto &v=*g.fbAper;
    auto &magic=v.at(0x2520000+0x40*which);
    const unsigned initial=g.x5Queues.bits();
    const unsigned flushed=g.flushes;
    assert(!g.gpuReady());
    magic=0;
    v.at(desc[2]+16)=uint32_t(desc[4]);
    v.at(desc[2]+20)=0;
    g.scratch[which]=0xdeadbeef;
    assert(g.adoptQueue(desc)==kIOReturnNotReady);
    magic=which?0x6f7a6f7a:0xfeedf00d;
    g.scratch[which]=0;
    assert(g.adoptQueue(desc)==kIOReturnNotReady);
    g.scratch[which]=0xdeadbeef;
    v.at(desc[2]+20)=1;
    assert(g.adoptQueue(desc)==kIOReturnNotReady);
    v.at(desc[2]+20)=0;
    g.gb=0;
    assert(g.adoptQueue(desc)==kIOReturnNotReady);
    g.gb=0x242;
    g.rb=initial?0:0xf0;
    assert(g.adoptQueue(desc)==kIOReturnNotReady);
    g.rb=0x20;
    assert(g.x5Queues.bits()==initial && !g.queuePublished && g.flushes==flushed);
    assert(g.adoptQueue(desc)==kIOReturnSuccess);
    assert(!g.gpuLock->held && g.flushes==flushed+1 && g.x5DmaSeen);
    assert(g.gq[which].ready && g.gq[which].wptr==desc[4] && g.gq[which].gfx==bool(which));
    assert(g.rawFence(g.gq[which])==g.gSeq && g.x5Last[which]==g.gSeq);
    assert(g.adoptQueue(desc)==kIOReturnBusy);
    assert(g.gpuReady()==bool(initial) && g.queuePublished==g.gpuReady());
    assert(g.x5Queues.bits()==(initial|(1u<<which)));
}
static void queues(PhxBringup &g,unsigned index){
    adopt(g,index,index==1);
    adopt(g,!index);
    assert(g.gpuReady() && g.x5Topology.enabled_rb_pipes_mask==13);
}
