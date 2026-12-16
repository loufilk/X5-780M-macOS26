// SPDX-License-Identifier: MIT
#include "tools/phxctl/csb_gfx11.h"
// Simulated MES proof. No hardware mapping or MMIO in the replay.
// Exercise the real MES validation stages. Supply only the hardware responses.
static void scheduleThrough(PhxBringup &g,unsigned count){
    auto &v=*g.fbAper;
    using S=x5::Schedule;
    auto upload=[&](uint64_t off,const uint32_t *data,uint32_t n){
        assert(!g.mesUpload(&g,off,reinterpret_cast<const uint8_t *>(data),n));
    };
    uint32_t zeros[256]{};
    if(count==3){
        for(unsigned i=0;i<4;++i)upload(S::ring+1024*i,zeros,1024);
        upload(S::wb,zeros,128);
    }
    for(unsigned i=count==3?0:3;i<count;++i){
        uint32_t cmd[128]{};
        S::request(cmd,g.fbMcBase,i);
        upload(S::wb+64,zeros,16);
        upload(S::ring+i*512,cmd,512);
        uint32_t ptr[]={(i+1)*128,0};
        upload(S::wb+16,ptr,8);
        assert(!g.x5Mes.schedule.acknowledged(
            reinterpret_cast<const volatile uint32_t *>(v.getVirtualAddress()),i+1));
        assert(!g.doorbellWrite(0x58,ptr[0]));
        v.at(S::wb+32)=i+1;
        v.at(S::wb+64)=1;
    }
}
static void adopt(PhxBringup &g,unsigned which,bool noCsb=false){
    const uint64_t test[2][6]={{0x2540000,1024,0x2541000,24,8,0x2550000},
                              {0x2570000,2048,0x2574000,0x458,968u,0x2580001}};
    const auto *desc=test[which];
    auto &v=*g.fbAper;
    auto &magic=v.at(0x2520000+0x40*which);
    const unsigned initial=g.x5Queues.bits();
    assert(which==initial);
    scheduleThrough(g,3+which);
    unsigned flushed=g.flushes;
    if(!initial)for(unsigned i=0;i<X5_CP_COUNT;++i)g.cp[i]=x5_cp[i].value;
    assert(!g.gpuReady());
    const auto va=X5_GART_VA+0x2520000+64*which;
    const auto page=X5_GART_PT+8*(0x2520000>>12);
    const auto base=desc[0]+(desc[4]-8)*4;
    const uint64_t pte=(g.fbPhys+0x2520000)|0x71;
    v.at(page)=uint32_t(pte);v.at(page+4)=uint32_t(pte>>32);
    const uint32_t cmd[]={0xc0017900u,0x40u+which,0xdeadbeefu,0xc0033700u,
        0x00100500u,uint32_t(va),uint32_t(va>>32),which?0x6f7a6f7au:0xfeedf00du};
    for(unsigned i=0;i<8;++i)v.at(base+4*i)=cmd[i];
    magic=0;
    v.at(desc[2]+16)=v.at(desc[2]+20)=0;
    auto publish=[&](uint32_t words){
        uint32_t ptr[]={words,0};
        return g.mesUpload(&g,desc[2]+16,ptr,8);
    };
    if(which)for(unsigned i=0;i<960;++i)
        v.at(0x2570000+4*i)=v.at(0x2576000+4*i)=kCsbGfx11[i];
    if(noCsb){
        assert(publish(8)==kIOReturnBadArgument);
        assert(!v.at(desc[2]+16) && !g.gpuLock->held && g.flushes==flushed);
        for(unsigned i=0;i<960;i++)for(unsigned mode=1;mode<=3;mode++){
            auto flip=[&]{
                if(mode&1)v.at(0x2570000+i*4)^=1;
                if(mode&2)v.at(0x2576000+i*4)^=1;
            };
            flip();
            assert(publish(968)==kIOReturnBadArgument);
            flip();
        }
        assert(!v.at(desc[2]+16) && !g.gpuLock->held && g.flushes==flushed);
        // A rejected short probe never changes the queue state.
    }
    assert(!publish(uint32_t(desc[4])));
    flushed=g.flushes;
    assert(!g.doorbellWrite(desc[3],desc[4]));
    g.scratch[which]=0xdeadbeef;
    assert(g.adoptQueue(desc,&g)==kIOReturnNotReady);
    magic=which?0x6f7a6f7a:0xfeedf00d;
    for(unsigned i=0;i<10;++i){
        auto &word=v.at(i<8?base+4*i:page+4*(i-8));
        word^=1;
        assert(g.adoptQueue(desc,&g)==kIOReturnNotReady);
        word^=1;
    }
    g.scratch[which]=0;
    assert(g.adoptQueue(desc,&g)==kIOReturnNotReady);
    g.scratch[which]=0xdeadbeef;
    v.at(desc[2]+20)=1;
    assert(g.adoptQueue(desc,&g)==kIOReturnNotReady);
    v.at(desc[2]+20)=0;
    g.gb=0;
    assert(g.adoptQueue(desc,&g)==kIOReturnNotReady);
    g.gb=0x242;
    g.rb=initial?0:0xf0;
    assert(g.adoptQueue(desc,&g)==kIOReturnNotReady);
    g.rb=0x20;
    assert(g.x5Queues.bits()==initial && !g.queuePublished && g.flushes==flushed);
    for(unsigned i=0;i<X5_CP_COUNT;++i)for(unsigned bit=0;bit<32;++bit){
        g.cp[i]^=1u<<bit;
        assert(g.adoptQueue(desc,&g)==kIOReturnNotReady);
        g.cp[i]^=1u<<bit;
        assert(!g.gpuLock->held && !g.gq[which].ready && g.x5Queues.bits()==initial &&
               g.flushes==flushed && !g.queuePublished);
    }
    if(g.x5Mes.held(&g))assert(g.adoptQueue(desc,&v)==kIOReturnNotPermitted);
    for(unsigned off:{16,20,32,36,64,68}){
        auto &word=v.at(x5::Schedule::wb+off);
        for(unsigned b=0;b<32;b++){
            word^=1u<<b;
            assert(g.adoptQueue(desc,&g)==kIOReturnNotReady);
            assert(!g.gpuLock->held && !g.gq[which].ready && g.x5Queues.bits()==initial);
            word^=1u<<b;
        }
    }
    if(which){
        for(unsigned i=0;i<960;i++){
            v.at(0x2570000+4*i)^=1u<<(i%32);
            assert(g.adoptQueue(desc,&g)==kIOReturnNotReady);
            v.at(0x2570000+4*i)^=1u<<(i%32);
        }
    }
    auto &stage=g.x5Mes.schedule.stage;
    const auto now=stage;
    for(stage=0;stage<=18;stage++)if(stage!=now)assert(g.adoptQueue(desc,&g)==kIOReturnNotReady);
    stage=now;
    assert(g.flushes==flushed);
    assert(g.adoptQueue(desc,&g)==kIOReturnSuccess);
    assert(!g.gpuLock->held && g.flushes==flushed+1 && g.x5DmaSeen);
    assert(g.gq[which].ready && g.gq[which].wptr==desc[4] && g.gq[which].gfx==bool(which));
    assert(g.rawFence(g.gq[which])==g.gSeq && g.x5Last[which]==g.gSeq);
    assert(g.adoptQueue(desc,&g)==(g.x5Mes.state()==X5_COMPLETE?kIOReturnNotPermitted:kIOReturnBusy));
    assert(g.gpuReady()==bool(initial) && g.queuePublished==g.gpuReady());
    assert(g.x5Queues.bits()==(initial|(1u<<which)));
}
static uint64_t read64(Memory &m,uint32_t at){return m.at(at)|(uint64_t(m.at(at+4))<<32);}
static void complete(PhxBringup &g,bool gfx,uint64_t seq){
    const auto &q=g.gq[gfx];
    g.fbAper->at(q.fenceOff)=uint32_t(seq);
    g.fbAper->at(q.fenceOff+4)=uint32_t(seq>>32);
}
static uint64_t post(PhxBringup &g,bool gfx,const uint64_t *va,const uint32_t *dw,uint32_t n){
    const auto &q=g.gq[gfx];
    const auto start=q.wptr;
    const auto flushed=g.flushes;
    const auto expect=g.gSeq+1;
    const auto tail=q.tail;
    uint64_t seq=0;
    assert(g.gpuSubmit(1,gfx,va,dw,n,&seq)==kIOReturnSuccess);
    assert(!g.gpuLock->held && g.flushes==flushed+2 && seq==expect && g.x5Last[gfx]==seq);
    assert(g.hwv[0].lastSeq==seq && q.tail==tail+1 && q.fseq[tail%64]==seq);
    assert(q.fend[tail%64]==q.wptr && q.fvmid[tail%64]==8 && q.fbinding[tail%64]==g.hwv[0].binding);
    uint64_t pos=start;
    auto check=[&](uint32_t word){
        assert(g.fbAper->at(q.ringOff+4*(pos%q.ringDw))==word);
        ++pos;
    };
    if(!gfx){
        const uint32_t ac[]={0xc0065800,0,0xffffffff,0xffffff,0,0,10,0xc3b1};
        for(auto word:ac)check(word);
    }
    for(unsigned i=0;i<n;i++){
        check(0xc0023f00);check(uint32_t(va[i]));
        check(uint32_t(va[i]>>32)|(va[i]>=0x800000000000ull?0xffff0000u:0u));
        check(dw[i]|(gfx?0x08000000u:0x08800000u));
    }
    check(0xc0064900);check(0x06603514);check(0x40000000);
    const uint64_t fence=g.fbMcBase+q.fenceOff;
    check(uint32_t(fence));check(uint32_t(fence>>32));check(uint32_t(seq));check(uint32_t(seq>>32));check(0);
    assert(pos==q.wptr && read64(*g.fbAper,q.wbOff+16)==pos && read64(g.db,q.dbByte)==pos);
    return seq;
}
static void badBuffers(PhxBringup &g,bool gfx){
    auto &q=g.gq[gfx];
    auto before=q;
    unsigned flushed=g.flushes;
    uint64_t seq=42,issued=g.gSeq,door=read64(g.db,q.dbByte);
    uint64_t va[2]={0x10000,0x20000};
    uint32_t dw[2]={1,16};
    auto bad=[&](uint64_t addr,uint32_t size,uint32_t n=2){
        va[1]=addr;dw[1]=size;
        assert(g.gpuSubmit(1,gfx,va,dw,n,&seq)==kIOReturnBadArgument);
        assert(seq==42 && g.gSeq==issued && q.wptr==before.wptr && q.tail==before.tail);
        assert(flushed==g.flushes && door==read64(g.db,q.dbByte) && !g.gpuLock->held);
    };
    bad(0,1);bad(0x20001,16);bad(0x20000,0);bad(0x20000,0x100000);
    bad(0x7ffffffffffcull,2);bad(0xfffffffffffcull,2);bad(0x1000000000000ull,1);
    bad(0x20000,1,0);bad(0x20000,1,PHXN_MAX_IBS+1);
}
static void drift(PhxBringup &g,bool gfx){
    const auto &q=g.gq[gfx];
    const auto next=q.wptr,last=g.gSeq,tick=g.hwTick,door=read64(g.db,q.dbByte);
    const auto flushes=g.flushes,tail=q.tail;
    const auto at=q.ringOff+4*(next%q.ringDw);
    const auto packet=g.fbAper->at(at);
    const uint64_t addr=0x20000;
    const uint32_t words=16;
    for(unsigned bit=0;bit<64;bit++){
        auto &word=g.fbAper->at(q.wbOff+16+4*(bit/32));
        uint64_t seq=~0ull;
        word^=1u<<(bit%32);
        assert(g.gpuSubmit(1,gfx,&addr,&words,1,&seq)==kIOReturnIOError);
        assert(!g.vmHealthy() && !g.registryOnline && !g.gpuLock->held);
        assert(g.gpuSubmit(1,!gfx,&addr,&words,1,&seq)==kIOReturnNotReady);
        assert(g.gSeq==last && seq==~0ull && q.wptr==next && q.tail==tail && g.hwTick==tick);
        assert(read64(g.db,q.dbByte)==door && g.flushes==flushes && g.fbAper->at(at)==packet);
        word^=1u<<(bit%32);
        // Reset only the memory fixture for independent faults.
        g.vmFaulted=false;
        g.registryOnline=true;
    }
}
static void foreignFence(PhxBringup &g,bool gfx){
    const uint64_t va=0x20000,prior=g.gpuRetired();
    const uint32_t dw=4;
    const auto a=post(g,gfx,&va,&dw,1);
    const auto b=post(g,!gfx,&va,&dw,1);
    const auto c=post(g,gfx,&va,&dw,1);
    complete(g,gfx,b);
    complete(g,!gfx,b);
    assert(g.gpuRetired()==prior);
    complete(g,gfx,a);
    assert(g.gpuRetired()==b);
    complete(g,gfx,c+1);
    assert(g.gpuRetired()<c);
    complete(g,gfx,c);
    assert(g.gpuRetired()==c);
}
static void submission(PhxBringup &g){
    uint64_t va[PHXN_MAX_IBS];
    uint32_t dw[PHXN_MAX_IBS];
    for(unsigned j=0;j<PHXN_MAX_IBS;j++){
        va[j]=0x10000+uint64_t(j)*0x100000+(uint64_t(j%2)<<47);
        dw[j]=1+j*73;
    }
    for(unsigned i=0;i<129;i++){
        uint32_t count=i%PHXN_MAX_IBS+1;
        auto start=g.gpuRetired();
        bool first=i%2;
        auto a=post(g,first,va,dw,count);
        auto b=post(g,!first,va,dw,count);
        complete(g,!first,b);
        assert(g.gpuRetired()==start);
        complete(g,first,a);
        assert(g.gpuRetired()==b && b==start+2);
    }
    for(auto &q:g.gq)assert(q.wptr>8*q.ringDw);
    g.isSleeping=true;
    assert(!g.gpuRetired());
    g.isSleeping=false;
}
static void queues(PhxBringup &g,unsigned index){
    if(index)g.gSeq=UINT32_MAX-16u;
    const uint64_t gfxFirst[]={0x2570000,2048,0x2574000,0x458,968,0x2580001};
    assert(g.adoptQueue(gfxFirst,&g)==kIOReturnNotReady && !g.x5Queues.bits());
    adopt(g,0);
    adopt(g,1,index==1);
    assert(g.gpuReady() && g.x5Topology.enabled_rb_pipes_mask==13);
    assert(g.vmidAlloc()==1);
    badBuffers(g,true);badBuffers(g,false);
    drift(g,true);drift(g,false);
    submission(g);
    foreignFence(g,true);foreignFence(g,false);
}

static void watchdogIdle(PhxBringup &g,bool gfx){
    auto &q=g.gq[gfx];
    uint64_t va=0x20000;
    uint32_t count=4;
    g.hangCheck();
    fakeTime+=10000000000ull;
    const auto start=fakeTime;
    auto ticket=post(g,gfx,&va,&count,1);
    assert(q.lastProgress==start && q.lastDone<ticket);
    fakeTime+=2000000000ull;
    g.hangCheck();
    assert(!g.aborts && q.lastProgress==start);
    auto second=post(g,gfx,&va,&count,1);
    assert(q.lastProgress==start);
    fakeTime+=999999999ull;
    g.hangCheck();
    assert(!g.aborts && q.lastProgress==start);
    complete(g,gfx,second);
    fakeTime+=1;
    g.hangCheck();
    assert(g.gpuRetired()==second && !g.aborts && q.lastProgress==fakeTime);
    puts("Watchdog excluded long idle time without resetting a live deadline");
}
