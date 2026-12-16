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
struct OSObject{virtual ~OSObject()=default;};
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
#define OSDynamicCast(T,p) dynamic_cast<T *>(p)
struct Ref:OSObject {
    unsigned owners=0;
    void retain(){++owners;}
    void release(){assert(owners);--owners;}
};
struct IOService:Ref {
    bool inactive=false;
    IOService *provider=nullptr;
    bool isInactive(){return inactive;}
    IOService *getProvider(){return provider;}
};
struct OSIterator:Ref {
    OSObject *items[4]{};
    unsigned next=0;
    bool valid=true;
    bool isValid(){return valid;}
    OSObject *getNextObject(){assert(next<4);return items[next++];}
};
using OSDictionary=Ref;
struct Accel:IOService {
    IOService *fPCI=nullptr;OSDictionary dictionary;OSIterator iterator;
    bool noDict=false,noIt=false;
    OSDictionary *serviceMatching(const char *){
        if(noDict)return nullptr;
        dictionary.retain();return &dictionary;
    }
    OSIterator *getMatchingServices(OSDictionary *m){
        assert(m==&dictionary && m->owners==1);
        if(noIt)return nullptr;
        iterator.retain();return &iterator;
    }
#include "Provider.inc"
};
static void providers(){
    for(unsigned n=0;n<12;n++){
        IOService primary,foreign,first,second;
        OSObject unrelated;
        Accel a;
        a.fPCI=&primary;first.provider=&primary;second.provider=&foreign;
        a.iterator.items[0]=&unrelated;a.iterator.items[1]=&second;a.iterator.items[2]=&first;
        if(n==1)a.fPCI=nullptr;
        if(n==2)primary.inactive=true;
        if(n==3)a.inactive=true;
        if(n==4)a.noDict=true;
        if(n==5)a.noIt=true;
        if(n==6)a.iterator.valid=false;
        if(n==7)first.inactive=true;
        if(n==8)second.provider=&primary;
        if(n==9)a.iterator.items[2]=nullptr;
        if(n==10)first.provider=&foreign;
        if(n==11){second.provider=&primary;second.inactive=true;}
        IOService *hit=a.x5NativeProvider();
        assert(hit==((!n || n==11)?&first:nullptr));
        if(hit)hit->release();
        assert(!a.dictionary.owners && !a.iterator.owners && !first.owners && !second.owners);
    }
    puts("12 same-parent provider selection cases");
}
int main(){
    providers();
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
