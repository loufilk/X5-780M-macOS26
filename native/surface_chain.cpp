// SPDX-License-Identifier: MIT
// Join the production C mark transport, the user-client method and the
// accelerator's escape via the pinned 40-byte ABI. All calls stay in process.
#include <atomic>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>
#include "X5Surface.h"
static unsigned x5_display(const void *);
#define X5_MARK_CHAIN
#define main route_unit
#include "surface_route.cpp"
#undef main
namespace display {
#define main table_unit
#include "surface_table.cpp"
#undef main
}
static unsigned x5_display(const void *addr){
    display::NVRMSurfShareEsc req{};
    static_assert(sizeof req==sizeof(PhxSurfShareEsc));
    memcpy(&req,addr,sizeof req);
    assert(req.version==NVRM_SURFSHARE_VERSION && (req.plane&NVRM_SS_PLANE_GPU_MARK));
    return display::nvSurfGpuEscape(&req);
}
static IOAccelPhxNativeClient client;
extern "C" int x5_route(uint64_t *in,uint64_t *out){
    IOExternalMethodArguments args{in,out};
    return client.doSurfGpuMark(&args);
}
extern "C" uint32_t nvmtl_vk_surface_gpu_mark(uint32_t,int);
int main(){
    a.parent=owner.parent=&pci;b.parent=&other;
    auto note=nvmtl_vk_surface_gpu_mark;
    assert(!note(0,0) && display::gSurfService==owner.getRegistryEntryID());
    assert(display::gSurfEpoch==owner.x5Epoch());
    unsigned shown=0,refused=0;
    for(unsigned count=1;count<=64;++count){
        unsigned good=0;
        for(unsigned id=1;id<=count;++id){
            const int ack=x5_surface_notify(note,id,1);
            good+=ack;refused+=!ack;
            assert(ack==int(id<=32) && display::held(id)==bool(ack));
        }
        const int wait=x5_surface_must_wait(1,0,1,x5_surface_acknowledged(count,good));
        assert(wait==(count>32));
        for(unsigned id=count;id;--id)assert(x5_surface_notify(note,id,0) && !display::held(id));
        ++shown;
    }
    assert(shown==64 && refused==528 && a.calls==4161 && !b.calls);
    a.inactive=true;
    assert(!x5_surface_notify(note,1,1) && !display::held(1) && !b.calls);
    client.x5ReleaseMark();balanced();
    display::IOLockFree(display::gSurfPendLock);assert(!display::locks);
    puts("4161 paired notifications, 64 batches, 528 full-table replies, hardware=false");
}
