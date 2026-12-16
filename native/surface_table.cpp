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
    IOLockFree(gSurfPendLock);assert(!locks);
    puts("1024 full-table refusals preserved all 32 pending surfaces");
}
