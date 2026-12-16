#include "BootClient.hpp"
#include "Digest.hpp"
#include <assert.h>
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
using namespace x5client;
struct Host {
    unsigned calls{}, fail{}, mode{}, staged{}, index{}, copies{};
    X5Layout live{0x12fc000000ull,0x2fd000000ull,512*X5_MIB,256*X5_MIB};
    const ImageSet *input{};
    unsigned call(unsigned op, const uint64_t *in, unsigned n, const uint8_t *src,
                  unsigned len, uint64_t *out, unsigned &got){
        bool bad = ++calls == fail;
        if (bad && !mode) return 0x123;
        if (bad && mode == 1) { got ^= 1; return 0; }
        if (op != 104) assert(!len && !src);
        switch(op) {
        case 0:
            assert(n == 2 && got == 4 && in[0] == 1 && in[1] == 256);
            out[0] = 0xc0001; out[1] = 34; out[2] = 64; out[3] = 8; break;
        case X5_SEL_LAYOUT:
            assert(n == 1 && got == 4 && in[0] == X5_LAYOUT_V1);
            memcpy(out, &live, sizeof(live)); break;
        case X5_SEL_BOOT:
            assert(n == 3 && got == 6 && in[0] == X5_BOOT_V1 && in[1] <= 2);
            assert(in[2] == (in[1] ? 9 : 0) || (!in[1] && in[2] == 10));
            out[0] = X5_BOOT_V1; out[1] = 9; out[2] = in[1];
            out[3] = in[1] == 1; out[4] = in[1] == 2 ? 3 : 0; out[5] = in[1] == 2;
            break;
        case 101:
            assert(n == 2 && got == 4 && in[0] == 1 && in[1] == X5_RING_OFF);
            out[0] = 0x80000000; out[1] = live.mc + X5_RING_OFF; break;
        case 104: {
            const auto &p = x5::payloads[index];
            assert(n == 1 && got == 0 && in[0] == p.offset + staged);
            assert(len && len <= 4096 && !(len & 3) && len <= p.size - staged);
            if (!fail) assert(!memcmp(src, input->data(index) + staged, len));
            staged += len; ++copies; break;
        }
        case 107: {
            uint32_t w[6]{};
            assert(n == 7 && got == 4 && x5::pspWords(in, n, w) && x5_psp(live, in[0], w, 6));
            if (in[0] == 0x20) { assert(staged == 2304 && index == 0); ++index; staged = 0; }
            else assert(index == 1 && staged == 0);
            break;
        }
        case 105: {
            const auto &p = x5::payloads[index++];
            assert(n == 3 && got == 4 && in[0] == p.kind && in[1] == p.offset &&
                   in[2] == p.size && staged == p.size);
            staged = 0; break;
        }
        case 106: assert(n == 2 && got == 4 && index == 18 && in[0] == 2 && !in[1]); break;
        case 100: assert(n == 2 && got == 2 && in[1] == (in[0] == 0x16));
                  out[0] = 1; out[1] = 0x5100 + in[0]; break;
        default: assert(false);
        }
        if (bad && got) out[0] = UINT64_MAX;
        return 0;
    }
};
int main(){
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
#endif
    ImageSet images;
    Host test;
    Receipt r{};
    assert(!BootClient(test, r).start(images) && test.calls == 0);
    assert(images.load([](const Pin &p, uint8_t *dst){
        return fread(dst, 1, p.bytes, stdin) == p.bytes;
    }, sha256));
    test.input = &images;
    Host stale;
    Receipt old{};
    assert(!BootClient(stale,old).start(images,10));
    assert(old.failed == 3 && !stale.copies && !old.loads);
    assert(BootClient(test, r).start(images) && r.acknowledged && !r.failed);
    assert(!BootClient(test, r).start(images) && test.calls == r.calls);
    assert(r.loads == 17 && r.pmfw == 0x5102 && r.driver == 0x5103);
    unsigned rejected = 0;
    for (unsigned i = 1; i <= r.calls; ++i) {
        for (unsigned mode = 0; mode < 3; ++mode) {
            Receipt x{};
            Host host{0,i,mode};
            host.input = &images;
            if (BootClient(host,x).start(images)) {
                assert(mode == 2 && host.calls == r.calls);
                continue;
            }
            assert(x.failed == i && !x.acknowledged && host.calls == i);
            assert(x.operation && strcmp(x.operation,"inputs"));
            assert(x.malformed==(mode==1) && x.transport==(!mode?0x123u:0u));
            if(x.last==107){
                assert((x.command==1 && !strcmp(x.operation,"load-toc") && i==7) ||
                       (x.command==2 && !strcmp(x.operation,"setup-tmr") && i==9));
            }else if(x.last==105){
                assert(x.command==x.loads+3 && x.payload==host.index+(mode<2));
            }else if(x.last==106){
                assert(x.command==20 && !strcmp(x.operation,"autoload"));
            }else{
                assert(!x.command);
                if(x.last==104)assert(x.payload==host.index+1);
            }
            ++rejected;
        }
    }
    assert(rejected == r.calls*3 - r.chunks);
    printf("PSP client: %u calls, %u chunks, %u bytes, %u faults stopped at source\n",
           r.calls,r.chunks,r.bytes,rejected);
}
