// SPDX-License-Identifier: MIT
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cassert>
#include <mutex>
struct IOLock { std::mutex m; };
static bool allow=true,server=true;
static unsigned locks=0,wakeups=0;
static IOLock *IOLockAlloc(){if(!allow)return nullptr;++locks;return new IOLock;}
static void IOLockFree(IOLock *l){assert(locks--);delete l;}
static void IOLockLock(IOLock *l){l->m.lock();}
static void IOLockUnlock(IOLock *l){l->m.unlock();}
static void IOLockWakeup(IOLock *,void *,bool){++wakeups;}
static int64_t gCntSurfMarks;
static void OSAddAtomic64(int64_t n,int64_t *v){__atomic_fetch_add(v,n,__ATOMIC_RELAXED);}
static int gSurfGpuOn=1;
struct NVRMSurfShareEsc {unsigned surfaceID,plane;};
static constexpr unsigned NVRM_SS_BUSY=0x80000007u,NVRM_SS_OFF=0x80000002u;
static void proc_selfname(char *name,size_t n){snprintf(name,n,"%s",server?"WindowServer":"application");}
#include "MarkTable.inc"
#include "MarkEscape.inc"
static unsigned mark(unsigned id,bool pending){
    const NVRMSurfShareEsc msg{id,0x80000000u|unsigned(pending)};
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
static uint64_t now,releaseAt;
static unsigned waits,lag,flips,symbols;
static uint64_t mach_absolute_time(){return now;}
static void clock_interval_to_deadline(unsigned n,unsigned scale,uint64_t *v){*v=now+uint64_t(n)*scale;}
static void absolutetime_to_nanoseconds(uint64_t ns,uint64_t *out){*out=ns;}
static void IOLockSleepDeadline(IOLock *l,void *event,uint64_t until,int mode){
    assert(mode==THREAD_UNINT && event==gSurfPend && now<until);
    ++waits;
    IOLockUnlock(l);
    if(releaseAt && releaseAt<=until){
        now=releaseAt;
        assert(!mark(51,false));releaseAt=0;
    }else now=until;
    now+=lag;
    IOLockLock(l);
}
#include "MarkWait.inc"
struct NVRMFlipRequest {};
struct IOSurface {unsigned getSurfaceID()const{return 51;}};
struct OSSymbol {
    static const OSSymbol *withCStringNoCopy(const char *key){
        static OSSymbol sym;assert(!strcmp(key,"nvFlipToSurfacePure"));++symbols;return &sym;
    }
    void release()const{assert(symbols==1);--symbols;}
};
struct IOService {
    int result=0;
    int callPlatformFunction(const OSSymbol *s,bool wait,NVRMFlipRequest *r,void *,void *,void *){
        assert(!held(51) && s && symbols==1 && !wait && r);++flips;return result;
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
    IOLockFree(gSurfPendLock);assert(!locks);
    puts("1024 full-table refusals preserved all 32 pending surfaces");
}
