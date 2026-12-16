// SPDX-License-Identifier: MIT
#include <atomic>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <thread>
#include <vector>
#define OSDeclareDefaultStructors(T)
#define APPLE_KEXT_OVERRIDE override
using UInt32=uint32_t;
using IOOptionBits=uint32_t;
using IOReturn=int;
enum {kIOReturnSuccess=0,kIOReturnNotAttached=-1};
struct IOMemoryDescriptor{};
struct IOExternalMethodArguments{unsigned selector;};
struct IOExternalMethodDispatch{};
struct OSObject{};
struct IOUserClient {
    std::atomic<unsigned> refs{1},closes{},terminations{},entered{},exited{},freed{};
    std::atomic<bool> go{};
    void retain(){assert(refs.fetch_add(1)>0);}
    void release(){assert(refs.fetch_sub(1)>0);}
    void terminate(){assert(!terminations++);}
    int forward(unsigned arg){
        assert(!closes && refs);++entered;
        while(!go.load())std::this_thread::yield();
        assert(!closes && refs);++exited;
        return arg%2?123:-7;
    }
    virtual IOReturn externalMethod(uint32_t sel,IOExternalMethodArguments *arg,IOExternalMethodDispatch *,OSObject *,void *){
        assert(arg && arg->selector==sel);return forward(sel);
    }
    virtual IOReturn clientMemoryForType(UInt32 type,IOOptionBits *,IOMemoryDescriptor **){return forward(type);}
    virtual IOReturn clientClose(){assert(entered==exited && !closes++);return 0;}
    virtual void free(){assert(!freed++);}
};
#include "Proxy.inc"
int main(){
    for(unsigned round=0;round<64;round++){
        IOUserClient inner;
        IOAccelNMXNativeProxy outer;outer.fInner=&inner;
        std::vector<std::thread> callers;
        for(unsigned i=0;i<8;i++)callers.emplace_back([i,&outer]{
            if(i&1)assert(outer.clientMemoryForType(i,nullptr,nullptr)==123);
            else{
                const unsigned op=i==0?15:i==2?16:i;
                IOExternalMethodArguments arg{op==15?3u:op==16?21u:op};
                assert(outer.externalMethod(op,&arg,nullptr,nullptr,nullptr)==(arg.selector%2?123:-7));
            }
        });
        while(inner.entered!=8)std::this_thread::yield();
        std::thread a([&]{assert(!outer.clientClose());}),b([&]{assert(!outer.clientClose());});
        a.join();b.join();
        assert(!inner.closes && inner.refs==1 && outer.refs==9 && outer.terminations==1);
        assert(outer.clientMemoryForType(1,nullptr,nullptr)==kIOReturnNotAttached);
        assert(outer.externalMethod(1,nullptr,nullptr,nullptr,nullptr)==kIOReturnNotAttached);
        inner.go=true;
        for(auto &t:callers)t.join();
        assert(!outer.fInner && outer.refs==1 && inner.refs==0 && inner.closes==1 && inner.exited==8);
        outer.free();assert(outer.freed==1 && inner.closes==1);
    }
    IOAccelNMXNativeProxy idle;
    assert(idle.clientMemoryForType(4,nullptr,nullptr)==kIOReturnNotAttached && idle.refs==1);
    idle.free();
    puts("Proxy lifetime verified for 512 active calls and 128 closing threads");
}
