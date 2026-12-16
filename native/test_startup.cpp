#include "StartupFixture.hpp"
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
