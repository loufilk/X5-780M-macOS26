// The real client calls the patched selector implementations. Only registers,
// the user-client dispatch and IOKit objects are represented by host storage.
#define main x5_replay_main
#include "replay.cpp"
#undef main
#include "boot_host.hpp"
int main(){
    ImageSet set;
    readVerified(set);
    Memory aperture;
    {
        PhxBringup g(aperture);
        Channel c(g);
        auto &k=c.client;
        const uint64_t hello[]={PHXN_ABI_VERSION,PHXN_HELLO_F_MINOR};
        uint64_t out[4]{};
        IOExternalMethodArguments a{};
        a.scalarInputCount=2; a.scalarInput=hello;
        a.scalarOutputCount=4; a.scalarOutput=out;
        assert(k.externalMethod(0,nullptr,nullptr,nullptr,nullptr)==kIOReturnBadArgument);
        for(unsigned i=0;i<8;i++){
            auto bad=a;
            if(!i)bad.scalarInput=nullptr;
            if(i==1)bad.scalarOutput=nullptr;
            if(i==2)bad.structureInputSize=1;
            if(i==3)bad.structureOutputSize=1;
            if(i==4)bad.structureInputDescriptor=&a;
            if(i==5)bad.structureOutputDescriptor=&a;
            if(i==6){bad.structureInput=out;bad.structureInputSize=4097;}
            if(i==7){bad.structureOutput=out;bad.structureOutputSize=4097;}
            assert(k.route(0,bad)==kIOReturnBadArgument && !k.hello);
        }
        assert(k.route(X5_SEL_BOOT,a)==kIOReturnNotReady);
        g.stopped=true;
        assert(k.route(0,a)==kIOReturnNotReady);
        g.stopped=false; g.isSleeping=true;
        assert(k.route(0,a)==kIOReturnNotReady);
        g.isSleeping=false; k.closing=true;
        assert(k.route(0,a)==kIOReturnNotOpen);
        k.closing=false;
        assert(!k.route(0,a) && k.hello);
        assert(k.route(PHXN_SEL_SUBMIT,a)==kIOReturnNotReady);
        assert(k.route(UINT32_MAX,a)==kIOReturnBadArgument);
        ++k.x5Opened;
        assert(k.route(0,a)==kIOReturnNotReady);
        assert(!g.posted && !g.ringMc);
        puts("16 rejected external calls and balanced lifecycle locks");
    }
    {
        PhxBringup g(aperture);
        Channel a(g), b(g);
        a.client.hello = b.client.hello = true;
        uint64_t words[X5_BOOT_WORDS]{};
        auto session = [&](Channel &c, uint64_t op, uint64_t epoch) {
            const uint64_t in[]{X5_BOOT_V1,op,epoch};
            unsigned n = X5_BOOT_WORDS;
            return c.call(X5_SEL_BOOT,in,3,nullptr,0,words,n);
        };
        const auto epoch = g.x5Epoch();
        assert(!session(a,X5_BOOT_QUERY,0) && words[1]==epoch && !words[2]);
        assert(session(a,X5_BOOT_BEGIN,0) && session(a,X5_BOOT_BEGIN,epoch+1));
        assert(!session(a,X5_BOOT_BEGIN,epoch) && words[2]==X5_RESERVED && words[3]);
        assert(session(b,X5_BOOT_BEGIN,epoch) && !words[3]);
        const uint64_t ring[]{1,X5_RING_OFF};
        unsigned n=4;
        assert(b.call(PHXN_SEL_DBG_PSP_RING,ring,2,nullptr,0,words,n)==kIOReturnNotPermitted);
        assert(!g.ringMc && !g.posted);
        const uint64_t early[]{0x16,1};
        n=2;
        assert(a.call(PHXN_SEL_DBG_SMU,early,2,nullptr,0,words,n)==kIOReturnNotPermitted);
        assert(!g.smuUsed);
        assert(session(a,X5_BOOT_SEAL,epoch) && session(b,X5_BOOT_SEAL,epoch));
        g.x5Fw.close(&a.client);
        assert(!session(b,X5_BOOT_QUERY,epoch) && words[2]==X5_INTERRUPTED);
        assert(session(b,X5_BOOT_BEGIN,epoch));
    }
    for (uint32_t size : {0u,1u,0x2000000u,0x3ffffffu,0x4000001u,0x8000000u,UINT32_MAX}) {
        PhxBringup g(aperture);
        Channel c(g);
        Receipt r{};
        g.requestedTmr=size;
        assert(!BootClient(c,r).start(set));
        assert(r.last==PHXN_SEL_DBG_PSP_RAW && r.loads==0 && r.chunks==1);
        assert(!g.pspStop && g.posted==1 && !g.tmrSetUp && !g.tmrSize && !g.x5Start.ready());
        uint32_t bytes=123;
        assert(!x5::tmrMismatch(g.tmrStop,g.x5Epoch()+1,bytes) && bytes==123);
        assert(x5::tmrMismatch(g.tmrStop,g.x5Epoch(),bytes) && bytes==size);
        assert(g.x5Start.step()==x5::Startup::Step::Failed && !g.x5Fw.sealed());
    }
    assert(!x5::tmrStop(0,0) && !x5::tmrStop(1,X5_TMR_LEN) && !x5::tmrStop(0x80000000ull,2));
    assert(x5::tmrStop(0x7fffffffu,UINT32_MAX)==INT64_MAX);
    for (unsigned i = 0; i <= 25; ++i) {
        PhxBringup g(aperture);
        Receipt r{};
        Channel channel(g);
        if (i == 1) channel.client.privileged = false;
        if (i == 2) g.debug = false;
        if (i == 3) g.createTimeout = true;
        if (i >= 4 && i <= 23) g.reject = i - 3;
        if (i == 5) g.rejection=0xffff0006u;
        if (i == 24) g.enableReply = 0xfe;
        if (i == 25) g.enableReply = 0;
        const bool ok = BootClient(channel, r).start(set,g.x5Epoch());
        assert(channel.calls == r.calls && channel.client.routed==r.calls && !g.mailbox.held);
        assert(g.x5Fw.sealed() == ok && !g.tmrStop);
        if(ok)assert(g.bootProperty==X5_COMPLETE);
        if(i>=4 && i<=23){
            const auto stop=g.pspStop, epoch=g.x5Epoch();
            assert(r.command==i-3 && r.transport==kIOReturnIOError);
            assert(stop && x5::pspFailure(stop,epoch,i-3)==g.rejection);
            assert(!x5::pspFailure(stop,epoch+1,i-3));
            for(unsigned other=0;other<=21;other++)
                if(other!=i-3)assert(!x5::pspFailure(stop,epoch,other));
            for(unsigned bit=32;bit<64;bit++)
                assert(!x5::pspFailure(stop^(UINT64_C(1)<<bit),epoch,i-3));
        }else assert(!g.pspStop);
        assert(ok == !i && r.acknowledged == ok && g.x5Start.ready() == ok);
        if (i) {
            assert(r.failed == r.calls && g.startup != 2);
            if (i <= 2) assert(!g.posted && !g.ringMc);
            if (i >= 4 && i <= 23) assert(g.posted == i-3);
        } else {
            assert(g.startup == 2 && g.posted == 20 && g.tmrSetUp);
            assert(!g.gpuReady() && r.chunks == 408 && r.loads == 17);
            printf("9 patched selectors, %u calls, 20 PSP completions, %u bytes, SMU acknowledged\n",
                   r.calls, r.bytes);
        }
    }
    for(unsigned n=1;n<=20;++n){
        // A completed fence on a valid-looking but relocated window is stale.
        PhxBringup g(aperture);
        Channel c(g);
        Receipt r{};
        g.moveAfter=n;
        if(n%2==0)g.reject=n;
        assert(!BootClient(c,r).start(set,g.x5Epoch()));
        assert(r.failed==r.calls && r.command==n && r.transport==kIOReturnNotReady);
        assert(g.posted==n && !g.x5Start.ready() && !g.x5Fw.sealed() && !g.pspStop);
        assert(!g.x5Start.command() && g.smuMessages==0 && !g.mailbox.held);
        if(n==1)assert(!g.tmrSize);
        if(n<=2)assert(!g.tmrSetUp);
    }
    puts("20 relocated aperture completions refused");
    for(unsigned n=1;n<=20;++n){
        PhxBringup g(aperture);
        Channel c(g);
        Receipt r{};
        g.drop=n;
        g.reject=n;
        assert(!BootClient(c,r).start(set));
        assert(r.command==n && r.transport==kIOReturnTimeout);
        assert(!g.pspStop && !g.tmrStop && !g.x5Fw.sealed() && g.posted==n && !g.x5Start.command());
    }
    assert(!x5::pspStop(0,1,1) && !x5::pspStop(0x800000,1,1));
    assert(!x5::pspStop(1,0,1) && !x5::pspStop(1,21,1) && !x5::pspStop(1,1,0));
    assert(x5::pspFailure(x5::pspStop(0x7fffff,20,UINT32_MAX),0x7fffff,20)==UINT32_MAX);
    puts("20 bound PSP rejections and 20 missing fences without a status");
    puts("25 blocked starts and 7 refused TMR sizes, no physical device");
}
