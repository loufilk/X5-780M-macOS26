// The real client calls the patched selector implementations. Only registers,
// the user-client dispatch and IOKit objects are represented by host storage.
#define main x5_replay_main
#include "replay.cpp"
#undef main
#include "BootClient.hpp"
using namespace x5client;
struct Channel {
    IOAccelPhxNativeClient client;
    unsigned calls = 0;
    explicit Channel(PhxBringup &g) : client(g) {
        client.hello = false;
        client.privileged = true;
        g.debug = true;
    }
    uint32_t call(uint32_t op, const uint64_t *args, uint32_t n, const uint8_t *p,
                  uint32_t bytes, uint64_t *out, uint32_t &count) {
        ++calls;
        IOExternalMethodArguments a{};
        a.scalarInputCount = n;
        a.scalarOutputCount = count;
        a.structureInput = p;
        a.structureInputSize = bytes;
        a.scalarInput = args;
        a.scalarOutput = out;
        assert(!op || client.hello);
        switch (op) {
        case X5_SEL_BOOT: return client.doBootSession(&a);
        case PHXN_SEL_HELLO: return client.doHello(&a);
        case X5_SEL_LAYOUT: return client.doX5Layout(&a);
        case PHXN_SEL_DBG_PSP_RING: return client.doDbgPspRing(&a);
        case PHXN_SEL_DBG_PSP_RAW: return client.doDbgPspRaw(&a);
        case PHXN_SEL_DBG_PSP_CTL: return client.doDbgPspCtl(&a);
        case PHXN_SEL_DBG_FW_STAGE: return client.doDbgFwStage(&a);
        case PHXN_SEL_DBG_PSP_LOADIPFW: return client.doDbgLoadIpFw(&a);
        case PHXN_SEL_DBG_SMU: return client.doDbgSmu(&a);
        default: assert(false); return kIOReturnUnsupported;
        }
    }
};
int main(){
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
#endif
    ImageSet set;
    // pins.images() authenticated the full files supplied on stdin. Digest.hpp
    // is tested independently to keep the Win32 headers out of kernel shims.
    assert(set.load([](const Pin &p, uint8_t *b){
        return fread(b, 1, p.bytes, stdin) == p.bytes;
    }, [](const Pin &, const uint8_t *){ return true; }));
    assert(getchar() == EOF);
    Memory aperture;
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
        assert(g.posted==1 && !g.tmrSetUp && !g.tmrSize && !g.x5Start.ready());
        assert(g.x5Start.step()==x5::Startup::Step::Failed && !g.x5Fw.sealed());
    }
    for (unsigned i = 0; i <= 25; ++i) {
        PhxBringup g(aperture);
        Receipt r{};
        Channel channel(g);
        if (i == 1) channel.client.privileged = false;
        if (i == 2) g.debug = false;
        if (i == 3) g.createTimeout = true;
        if (i >= 4 && i <= 23) g.reject = i - 3;
        if (i == 24) g.enableReply = 0xfe;
        if (i == 25) g.enableReply = 0;
        const bool ok = BootClient(channel, r).start(set,g.x5Epoch());
        assert(channel.calls == r.calls && !g.mailbox.held);
        assert(g.x5Fw.sealed() == ok);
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
    puts("25 blocked starts and 7 refused TMR sizes, no physical device");
}
