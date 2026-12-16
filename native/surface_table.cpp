// SPDX-License-Identifier: MIT
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cassert>
#include <mutex>
#include <thread>
#include <vector>
struct IOLock { std::mutex m; };
static bool allow=true,server=true;
static std::atomic<unsigned> locks{0};
static unsigned wakeups=0;
static IOLock *IOLockAlloc(){if(!allow)return nullptr;++locks;return new IOLock;}
static void IOLockFree(IOLock *l){assert(locks--);delete l;}
static void IOLockLock(IOLock *l){l->m.lock();}
static void IOLockUnlock(IOLock *l){l->m.unlock();}
static void IOLockWakeup(IOLock *,void *,bool){++wakeups;}
static int64_t gCntSurfMarks;
static int64_t OSAddAtomic64(int64_t n,int64_t *v){return __atomic_fetch_add(v,n,__ATOMIC_RELAXED);}
static int gSurfGpuOn=1;
struct NVRMSurfShareEsc {unsigned surfaceID,plane,hClient,pad;uint64_t size;};
static constexpr unsigned NVRM_SS_BUSY=0x80000007u,NVRM_SS_OFF=0x80000002u;
static void proc_selfname(char *name,size_t n){snprintf(name,n,"%s",server?"WindowServer":"application");}
#include "MarkTable.inc"
#include "MarkEscape.inc"
static constexpr uint64_t service=UINT64_C(0x12345678abcdef01);
static unsigned mark(unsigned id,bool pending,uint64_t epoch=1,uint64_t provider=service){
    const NVRMSurfShareEsc msg{id,0x80000000u|unsigned(pending),unsigned(provider),unsigned(provider>>32),epoch};
    return nvSurfGpuEscape(&msg);
}
static bool held(unsigned id){
    for(auto &slot:gSurfPend)if(slot.id==id)return true;
    return false;
}
using IOReturn=int;
enum {kNvFlipShown,kNvFlipKept,kNvFlipRefused};
enum {kIOReturnSuccess,kIOReturnBusy,kIOReturnNoMemory};
static constexpr int THREAD_UNINT=3,kMillisecondScale=1000000,kSurfGpuWaitMs=100;
static int gSurfWaitMaxUs;
static int64_t gCntSurfWaits,gCntSurfTimeouts;
static std::atomic<uint64_t> now{0};
static uint64_t releaseAt;
static unsigned waits,lag,flips,symbols;
static bool advancing;
static uint64_t mach_absolute_time(){return now;}
static void clock_interval_to_deadline(unsigned n,unsigned scale,uint64_t *v){*v=now+uint64_t(n)*scale;}
static void absolutetime_to_nanoseconds(uint64_t ns,uint64_t *out){*out=ns;}
static void IOLockSleepDeadline(IOLock *l,void *event,uint64_t until,int mode){
    assert(mode==THREAD_UNINT && now<until);
    if(event!=gSurfPend){now=until;return;}
    ++waits;
    IOLockUnlock(l);
    if(advancing){
        now+=10;
        assert(!mark(0,false,2) && !mark(51,true,2));
    }else if(releaseAt && releaseAt<=until){
        now=releaseAt;
        assert(!mark(51,false));releaseAt=0;
    }else now=until;
    now+=lag;
    IOLockLock(l);
}
#include "MarkWait.inc"
struct NVRMFlipRequest {unsigned frame=0;};
struct OSObject {
    std::atomic<unsigned> refs{0};
    void retain(){++refs;}
    void release(){assert(refs--);}
};
struct IOSurface:OSObject {unsigned id=51;unsigned getSurfaceID()const{return id;}};
struct OSSymbol {
    static const OSSymbol *withCStringNoCopy(const char *key){
        static OSSymbol sym;assert(!strcmp(key,"nvFlipToSurfacePure"));++symbols;return &sym;
    }
    void release()const{assert(symbols==1);--symbols;}
};
struct IOService:OSObject {
    int result=0;unsigned shown=0;
    int callPlatformFunction(const OSSymbol *s,bool wait,NVRMFlipRequest *r,void *,void *,void *){
        assert(!held(51) && s && symbols==1 && !wait && r);shown=r->frame;++flips;return result;
    }
};
#include "MarkFlip.inc"
static void timed(){
    IOService fb;
    IOSurface s;
    NVRMFlipRequest f;
    auto flip=[&]{return nvAccelFlipOutcome(nvAccelSubmitReady(&fb,&s,&f));};
    assert(flip()==kNvFlipShown && flips==1 && !waits);
    assert(!mark(51,true));
    assert(flip()==kNvFlipKept && held(51) && flips==1);
    assert(flip()==kNvFlipKept && held(51) && flips==1);
    gSurfGpuOn=0;
    assert(mark(51,true)==NVRM_SS_OFF && mark(0,false)==NVRM_SS_OFF);
    releaseAt=now+99999999;
    assert(flip()==kNvFlipShown && !held(51) && flips==2);
    gSurfGpuOn=1;
    assert(!mark(51,true));
    releaseAt=now+100000000;
    assert(flip()==kNvFlipKept && !held(51) && flips==2);
    assert(flip()==kNvFlipShown && flips==3);
    assert(!mark(51,true));
    releaseAt=now+1;lag=200000000;
    assert(flip()==kNvFlipKept && !held(51) && flips==3);
    assert(waits==5 && gCntSurfWaits==1 && gCntSurfTimeouts==4 && gSurfWaitMaxUs==200000);
    fb.result=kIOReturnBusy;assert(flip()==kNvFlipKept);
    fb.result=kIOReturnNoMemory;assert(flip()==kNvFlipRefused && !symbols && flips==5);
    puts("Four expired flips held, no incomplete surface read");
}
using SInt32=int32_t;
using SInt64=int64_t;
using event_t=void *;
enum {kNvMaxFB=5,kMicrosecondScale=1000};
static int64_t gCntIopFlip,gCntIopAsync,gCntIopLate,gCntIopAsyncRefused,gCntIopFlipNo[8],gCntIopAsyncDrop;
static bool gIopFlipped[kNvMaxFB],gIopAsync=true;
static IOSurface *gIopFlipPrev[kNvMaxFB],*gIopFlipFront[kNvMaxFB];
static unsigned gIopFlipLogs,signals;
#define ALOG(...) ((void)0)
static uint64_t nvAccelFlipWaitUs(IOService *){return 750;}
static void _ZN18IOAccelDisplayPipe26signalTransactionInterruptEPv(void *p,void *){assert(p);++signals;}
static bool refuseCall=false;
struct thread_call {void (*cb)(void *,void *);void *arg;bool pending;};
static thread_call *thread_call_allocate(void (*f)(void *,void *),void *p){return refuseCall?nullptr:new thread_call{f,p,false};}
static void thread_call_enter(thread_call *c){assert(!c->pending);c->pending=true;}
#include "AsyncData.inc"
#include "AsyncWork.inc"
static void work(unsigned h){
    auto *c=gIopAs[h].call;assert(c && c->pending);c->pending=false;c->cb(c->arg,nullptr);
}
static void frames(){
    IOService fb;IOSurface a,b,c;
    NVRMFlipRequest r{1};OSObject pipe;
    auto send=[&](IOSurface &s,unsigned id){r.frame=id;assert(nvAccelIopAsyncStart(&pipe,&fb,0,&s,&r));};
    send(a,1);assert(!mark(0,false,3));send(b,2);
    assert(nvAccelIopAsyncBusy(&pipe) && a.refs==1 && b.refs==1);
    work(0);
    assert(!nvAccelIopAsyncBusy(&pipe) && fb.shown==2 && !a.refs && b.refs==1);
    assert(gCntIopLate==1 && gCntIopFlip==1 && signals==2);
    send(a,3);send(b,4);send(c,5);
    assert(b.refs==1 && c.refs==1 && gCntIopAsyncDrop==1);
    assert(!mark(0,false,4));
    work(0);
    assert(!a.refs && !c.refs && b.refs==1 && fb.shown==2);
    assert(gCntIopLate==3 && gCntIopFlip==1 && signals==4);
    send(c,6);work(0);
    assert(fb.shown==6 && gIopFlipPrev[0]==&b && gIopFlipFront[0]==&c && signals==5);
    b.release();c.release();assert(!b.refs && !c.refs);
    gIopFlipPrev[0]=gIopFlipFront[0]=nullptr;
    delete gIopAs[0].call;gIopAs[0]={};
    IOLockFree(gIopAsLock);gIopAsLock=nullptr;
    assert(!fb.refs && !pipe.refs);
    puts("Six async frames, three stale, one replaced, two shown");
}
static void contested(){
    IOService fb;OSObject pipe,foreign;
    IOSurface surfaces[32];
    NVRMFlipRequest r{1};
    assert(!nvAccelIopAsyncStart(&pipe,&fb,5,surfaces,&r));
    allow=false;assert(!nvAccelIopAsyncStart(&pipe,&fb,1,surfaces,&r));allow=true;
    refuseCall=true;assert(!nvAccelIopAsyncStart(&pipe,&fb,1,surfaces,&r));refuseCall=false;
    assert(!nvAccelIopAsyncBusy(&pipe) && !fb.refs && !pipe.refs && !surfaces[0].refs);
    IOLockFree(gIopAsLock);gIopAsLock=nullptr;
    const auto old=gCntIopAsyncDrop;
    std::atomic<unsigned> entered{0};
    std::vector<std::thread> callers;
    for(unsigned i=0;i<32;i++)callers.emplace_back([&,i]{
        NVRMFlipRequest q{i+1};
        ++entered;while(entered!=32)std::this_thread::yield();
        assert(nvAccelIopAsyncStart(&pipe,&fb,1,&surfaces[i],&q));
    });
    for(auto &t:callers)t.join();
    auto &e=gIopAs[1];
    assert(locks==2 && e.busy && e.call && e.call->pending && pipe.refs==1 && fb.refs==1);
    assert(e.s && e.next && e.s!=e.next && e.s==&surfaces[e.f.frame-1] && e.next==&surfaces[e.nextF.frame-1]);
    assert(gCntIopAsyncDrop-old==30);
    assert(nvAccelIopAsyncStart(&foreign,&fb,1,&surfaces[1],&r));
    assert(!foreign.refs && !nvAccelIopAsyncBusy(&foreign) && gCntIopAsyncDrop-old==31);
    for(auto &s:surfaces)assert(s.refs==unsigned(&s==e.s || &s==e.next));
    const auto last=e.nextF.frame;
    work(1);
    assert(fb.shown==last && !e.busy && !pipe.refs && !fb.refs && !e.fb && !e.pipe && !e.next);
    gIopFlipFront[1]->release();gIopFlipPrev[1]->release();
    gIopFlipFront[1]=gIopFlipPrev[1]=nullptr;
    for(auto &s:surfaces)assert(!s.refs);
    delete e.call;e={};
    IOLockFree(gIopAsLock);gIopAsLock=nullptr;
    puts("32 concurrent presenters, one active and one queued, no cross-pipe replacement");
}
int main(){
    allow=false;
    assert(mark(0,false)==NVRM_SS_BUSY && mark(1,true)==NVRM_SS_BUSY);
    server=false;assert(mark(1,true)==NVRM_SS_OFF);server=true;
    gSurfGpuOn=0;assert(mark(1,true)==NVRM_SS_OFF);gSurfGpuOn=1;
    allow=true;assert(!mark(0,false) && locks==1 && !gCntSurfMarks);
    for(unsigned i=1;i<=32;i++)assert(!mark(i,true));
    for(unsigned i=33;i<=1056;i++){
        assert(mark(i,true)==NVRM_SS_BUSY && !held(i));
        assert(!mark(i,false));
        for(unsigned k=1;k<=32;k++)assert(held(k));
    }
    assert(!wakeups);
    for(unsigned k=1;k<=32;k++){
        assert(!mark(k,true) && !mark(k,false) && !held(k));
        assert(!mark(k+10000,true) && held(k+10000));
    }
    for(unsigned k=1;k<=32;k++)assert(!mark(k+10000,false));
    assert(wakeups==64 && gCntSurfMarks==1184);
    timed();
    for(unsigned k=1;k<=32;k++)assert(!mark(k,true));
    for(unsigned bit=0;bit<64;bit++){
        assert(mark(0,false,2,service^(UINT64_C(1)<<bit))==NVRM_SS_BUSY);
        assert(mark(0,false,1) == 0 && mark(1,false,2)==NVRM_SS_BUSY);
        for(unsigned k=1;k<=32;k++)assert(held(k));
    }
    assert(mark(0,false,0)==NVRM_SS_BUSY && mark(0,true,2)==NVRM_SS_BUSY);
    assert(!mark(1,false) && !mark(51,true));
    IOService fb; IOSurface s; NVRMFlipRequest f;
    advancing=true;lag=0;
    assert(nvAccelSubmitReady(&fb,&s,&f)==kIOReturnBusy && flips==5 && held(51));
    for(unsigned k=1;k<=32;k++)assert(!held(k));
    assert(mark(51,false,1)==NVRM_SS_BUSY && held(51) && mark(0,false,1)==NVRM_SS_BUSY);
    assert(!mark(0,false,2) && held(51) && !mark(51,false,2) && !held(51));
    puts("64 foreign providers refused, wake discarded the old flip and preserved the new hold");
    frames();contested();
    IOLockFree(gSurfPendLock);assert(!locks);
    puts("1024 full-table refusals preserved all 32 pending surfaces");
}
