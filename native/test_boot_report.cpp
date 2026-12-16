// The device and its return codes are synthetic. No system firmware calls.
#include "StartupFixture.hpp"
constexpr uint32_t kIOReturnIOError=0xe00002ca, kIOReturnTimeout=0xe00002d6;
#include "BootReport.hpp"
struct Provider {
    uint64_t entry=1001;
    struct { uint64_t parent=1004; } initial;
    uint32_t rejection(unsigned command) const {return command ? 0xffff0006u:0;}
};
int main(){
#ifdef _WIN32
    _setmode(_fileno(stdin),_O_BINARY);
#endif
    ImageSet images;
    assert(images.load([](const Pin &p, uint8_t *dst){
        return fread(dst,1,p.bytes,stdin)==p.bytes;
    },sha256));
    Provider dev;
    for(unsigned mode=0; mode<5; ++mode){
        for(unsigned i=1; i<=439; ++i){
            Host host{0,i,mode<3?mode:0u};
            host.input=&images;
            if(mode>=3) host.injected=mode==3?kIOReturnTimeout:kIOReturnIOError;
            Receipt r{};
            if(BootClient(host,r).start(images,9)){
                assert(mode==2 && r.calls==439);
                continue;
            }
            assert(r.failed==i && r.calls==i && host.calls==i);
            assert(reportFirmware(dev,r,false)==6);
        }
    }
    Host host{};
    host.input=&images;
    Receipt r{};
    assert(BootClient(host,r).start(images,9) && r.acknowledged && r.calls==439);
    assert(reportFirmware(dev,r,false)==6);  // close or final provider check failed
}
