#pragma once
// Memory-only bridge from pinned whole-file input to the patched selector bodies.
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
static inline void readVerified(x5client::ImageSet &set){
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
#endif
    // pins.images() authenticated the full files supplied on stdin. Digest.hpp
    // is tested independently to keep the Win32 headers out of kernel shims.
    assert(set.load([](const Pin &p, uint8_t *b){
        return fread(b, 1, p.bytes, stdin) == p.bytes;
    }, [](const Pin &, const uint8_t *){ return true; }));
    assert(getchar() == EOF);
}

static inline void startVerified(PhxBringup &g){
    ImageSet set;
    readVerified(set);
    Receipt r{};
    Channel channel(g);
    assert(BootClient(channel,r).start(set,g.x5Epoch()));
    assert(r.acknowledged && r.loads==17 && r.chunks==408 && r.calls==439);
    assert(g.x5Start.ready() && g.x5Fw.sealed() && g.tmrSetUp && !g.gpuReady());
    g.x5Fw.close(&channel.client);
    assert(g.x5Fw.sealed());
    g.debug=false;
    fprintf(stderr,"X5 verified firmware %u calls %u bytes %u PSP completions\n",
            r.calls,r.bytes,g.posted);
}
