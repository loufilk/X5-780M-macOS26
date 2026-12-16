// SPDX-License-Identifier: MIT
#include <atomic>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>
using IOReturn=int;
enum {kIOReturnSuccess,kIOReturnBadArgument,kIOReturnNotFound,kIOReturnNoMemory,kIOReturnNotReady};
struct OSObject {
    virtual ~OSObject()=default;
    mutable std::atomic<unsigned> refs{0};
    void retain()const{refs.fetch_add(1);}
    void release()const{assert(refs.fetch_sub(1));}
};
#define OSDynamicCast(type,p) dynamic_cast<type *>(p)
struct OSIterator: OSObject {
    unsigned index=0;
    OSObject *getNextObject();
    bool isValid()const;
    void release(){delete this;}
};
struct OSDictionary:OSObject {};
struct OSSymbol:OSObject {static const OSSymbol *withCStringNoCopy(const char *);};
static unsigned fail;
static OSDictionary dict;
static OSSymbol symbol;
struct IOService:OSObject {
    IOService *parent=nullptr;
    bool inactive=false;
    std::atomic<unsigned> calls{0};
    IOService *getProvider(){return parent;}
    uint64_t getRegistryEntryID(){return UINT64_C(0x12345678abcdef01);}
    uint64_t x5Epoch(){return UINT64_C(0x100000002);}
    bool vmHealthy(){return fail!=8;}
    bool isInactive(){return inactive;}
    static OSDictionary *serviceMatching(const char *s){
        assert(!strcmp(s,"NMXAccel"));
        if(fail==1)return nullptr;
        dict.retain();return &dict;
    }
    static OSIterator *getMatchingServices(OSDictionary *m){
        assert(m==&dict && dict.refs);
        return fail==2?nullptr:new OSIterator;
    }
    IOReturn callPlatformFunction(const OSSymbol *,bool,void *,void *,void *,void *);
};
static IOService owner,pci,other,a,b;
OSObject *OSIterator::getNextObject(){
    OSObject *v[]={&dict,&b,&a,nullptr};
    return v[index++];
}
bool OSIterator::isValid()const{return fail!=3;}
const OSSymbol *OSSymbol::withCStringNoCopy(const char *name){
    assert(!strcmp(name,"nvSurfVram"));
    if(fail==7)return nullptr;
    symbol.retain();return &symbol;
}
struct IOExternalMethodArguments {uint64_t *scalarInput,*scalarOutput;};
static bool shape(IOExternalMethodArguments *,int a,int b,int c,int d){return a==2 && b==1 && !c && !d;}
struct IOAccelPhxNativeClient {
    IOService *x5MarkTarget=nullptr,*owner=&::owner;
    const OSSymbol *x5MarkFunction=nullptr;
    void *task=this;
    void x5ReleaseMark();
    IOReturn doSurfGpuMark(IOExternalMethodArguments *);
    IOReturn mark(uint64_t sid,uint64_t pending){
        uint64_t in[]={sid,pending},out=74;
        IOExternalMethodArguments args{in,&out};
        auto result=doSurfGpuMark(&args);
        assert(out==(result?74u:fail==9?0x80000002u:0u));
        return result;
    }
};
#include "MarkRoute.inc"
IOReturn IOService::callPlatformFunction(const OSSymbol *fn,bool wait,void *addr,void *task,void *op,void *){
    auto &s=*static_cast<PhxSurfShareEsc *>(addr);
    assert(this==&a && refs && fn==&symbol && symbol.refs && task && !wait && uintptr_t(op)==0xe3);
    assert(s.version==2 && s.plane>>31 && s.status==0x80000002u);
    assert(s.pad==0x12345678 && s.hClient==0xabcdef01 && s.size==owner.x5Epoch());
    ++calls;
#ifdef X5_MARK_CHAIN
    s.status=x5_display(&s);
#else
    s.status=0;
#endif
    return fail==9;
}
static void balanced(){assert(!dict.refs && !symbol.refs && !a.refs && !b.refs);}
int main(){
    owner.parent=&pci;a.parent=&pci;b.parent=&other;
    for(fail=1;fail<=9;fail++){
        IOAccelPhxNativeClient c;
        pci.inactive=fail==4;
        a.inactive=fail==5;
        b.parent=fail==6?&pci:&other;
        assert((c.mark(12,1)!=0)==(fail!=9));
        c.x5ReleaseMark();balanced();
    }
    fail=0;a.calls=0;
    IOAccelPhxNativeClient c;
    assert(c.mark(0,1) && c.mark(42,2) && c.mark(UINT64_C(1)<<32,0));
    assert(!a.calls && !b.calls);
    std::atomic<unsigned> entered{0};
    std::vector<std::thread> callers;
    for(unsigned n=0;n<16;n++)callers.emplace_back([&c,&entered,n]{
        ++entered;while(entered!=16)std::this_thread::yield();
        for(unsigned i=0;i<256;i++)assert(!c.mark(n+1,i%2));
    });
    for(auto &t:callers)t.join();
    assert(a.calls==4096 && a.refs==1 && symbol.refs==1 && !b.calls);
    a.inactive=true;assert(c.mark(12,0));
    a.inactive=false;a.parent=&other;assert(c.mark(12,0));
    a.parent=&pci;owner.parent=nullptr;assert(c.mark(12,0));
    assert(a.calls==4096 && !b.calls);
    c.x5ReleaseMark();balanced();
    puts("4096 concurrent surface marks, 15 provider and argument faults, balanced references");
    return 0;
}
