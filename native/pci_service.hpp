// SPDX-License-Identifier: MIT
#pragma once
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include "PhxNativeABI.h"
#include "X5Pci.hpp"
#include "X5Regions.h"
#include "X5Queues.hpp"
#include "X5MesOwner.hpp"
#include "X5Registry.h"
#include "X5Lease.hpp"
using UInt8=uint8_t;
using IOReturn=int;
enum { kIOReturnSuccess=0,kIOPCIConfigCommand=4,kIOPCIConfigBaseAddress0=16,
       kIOPCIConfigBaseAddress2=24,kIOPCIConfigBaseAddress5=36,kMillisecondScale=1000000,
       IOPMDeviceUsable=1,IOPMPowerOn=2,IOPMAckImplied=0,kIOPMAckImplied=0 };
struct IOPMPowerState {unsigned f[12];};
static int gSysctlUp,sysctl__debug_phxbos_flush,sysctl__debug_phxbos_flush_bytes,
           sysctl__debug_phx_hang_ms,sysctl__debug_phx_hang_kills;
static void sysctl_unregister_oid(int *){assert(false);}
template<class... T> static void IOLog(T...){}
struct Scenario {
    bool off{},badParent{},inactive{},blackout{},badPm{},noTimer{};
    unsigned live{},nlock{},badLock{},reads{},badRead{},configWrites{},published{},events{},pm{};
    uint64_t now=0,readyAt=0,pauseExtra=0,fenceDelay=0;
    uint32_t flush=0x1000;
    unsigned loss=0,loseOnRead=0,flushMoveAt=0;
    unsigned fenceReads=0,cancels=0,waits=0;
    int badMap=-1,badVirtual=-1,badResource=-1;
};
static Scenario sim;
static bool PE_parse_boot_argn(const char *name,void *,int){
    return sim.off && !strcmp(name,"-phxbringupoff");
}
struct Lock {bool held=false;};
using IOLock=Lock;
using IORWLock=Lock;
static Lock *IOLockAlloc(){
    if(++sim.nlock==sim.badLock)return nullptr;
    ++sim.live;return new Lock;
}
static void IOLockFree(Lock *l){assert(l && sim.live && !l->held);--sim.live;delete l;}
static Lock *IORWLockAlloc(){return IOLockAlloc();}
static void IORWLockFree(Lock *l){IOLockFree(l);}
static void IORWLockWrite(Lock *l){assert(!l->held);l->held=true;}
static void IORWLockUnlock(Lock *l){assert(l->held);l->held=false;}
static void IOLockLock(Lock *l){IORWLockWrite(l);}
static void IOLockUnlock(Lock *l){IORWLockUnlock(l);}
static uint64_t mach_absolute_time(){return sim.now;}
static void absolutetime_to_nanoseconds(uint64_t now,uint64_t *ns){*ns=now;}
static void IOSleep(unsigned ms){sim.now+=ms*1000000ull+sim.pauseExtra;}
#define bzero(ptr,len) memset(ptr,0,len)
using thread_call_t=bool *;
using thread_call_param_t=void *;
static bool *thread_call_allocate(void (*)(void *,void *),void *){
    if(sim.noTimer)return nullptr;
    ++sim.live;return new bool(false);
}
static void thread_call_enter_delayed(bool *p,uint64_t d){assert(p && !*p && d);*p=true;++sim.events;}
static Lock *watchedGpu;
static bool thread_call_cancel_wait(bool *p){
    assert(p && (!watchedGpu || !watchedGpu->held));
    if(*p){*p=false;++sim.cancels;return true;}
    ++sim.waits;return false;
}
static void thread_call_free(bool *p){assert(p && !*p && sim.live);delete p;--sim.live;}
static void clock_interval_to_deadline(uint64_t ms,uint64_t scale,uint64_t *d){*d=ms*scale;}
struct OSObject {
    unsigned refs=1;
    void retain(){++refs;}
    void release(){assert(refs);--refs;}
};
#define OSSafeReleaseNULL(x) do { if(x){(x)->release();(x)=nullptr;} } while(0)
#define OSDynamicCast(T,v) dynamic_cast<T *>(v)
struct OSData:OSObject{
    static OSData *withBytes(const char *,unsigned){static OSData d;d.refs=1;return &d;}
};
struct IOService:OSObject {
    std::map<std::string,uint64_t> props;
    virtual ~IOService()=default;
    bool start(IOService *){return !sim.badParent;}
    void stop(IOService *){}
    void free(){}
    bool setProperty(const char *key,uint64_t v,int){props[key]=v;return true;}
    bool setProperty(const char *key,bool v){props[key]=v;return true;}
    bool setProperty(const char *key,const char *v){return setProperty(key,v!=nullptr);}
    bool setProperty(const char *key,OSData *d){return setProperty(key,d!=nullptr);}
    void removeProperty(const char *key){props.erase(key);}
    void PMinit(){assert(!sim.pm);sim.pm=1;}
    void joinPMtree(IOService *){assert(sim.pm==1);}
    IOReturn registerPowerDriver(IOService *,IOPMPowerState *,unsigned count){
        assert(count==2 && sim.pm==1);return sim.badPm?-1:0;
    }
    void PMstop(){assert(sim.pm==1);sim.pm=0;}
    void registerService(){assert(sim.pm);++sim.published;}
};
struct IOMemoryMap:OSObject {
    uint64_t base=0,length=0,va=0;
    uint64_t getVirtualAddress()const{return va;}
    uint64_t getPhysicalAddress()const{return base;}
    uint64_t getLength()const{return length;}
};
using IODeviceMemory=IOMemoryMap;
using IOBufferMemoryDescriptor=OSObject;
struct IOPCIDevice:IOService {
    uint16_t vendor=0x1002,device=0x1900,sv=0x1d05,sd=0x5008,cmd=2;
    uint8_t rev=0xba;
    IOMemoryMap maps[3],resources[3];
    IOPCIDevice(){
        for(int i=0;i<3;++i){
            maps[i].base=0x100000000ull+(0x20000000ull*i);
            maps[i].length=i==0?256*X5_MIB:i==1?2*X5_MIB:512*1024;
            maps[i].va=maps[i].base+0x300000000ull;
            resources[i]=maps[i];
        }
    }
    bool isInactive()const{return sim.inactive || (sim.loss==1 && sim.now); }
    uint8_t configRead8(int k){assert(k==8);return sim.loss==2 && sim.now?0:rev;}
    uint16_t configRead16(int k){
        if(sim.loss==3 && sim.now && k==4)return 0;
        switch(k){
            case 0:return vendor;case 2:return device;case 4:return cmd;case 0x2c:return sv;case 0x2e:return sd;
            default:assert(false);return 0xffff;
        }
    }
    bool setBusMasterEnable(bool on){
        const bool old=cmd&4;++sim.configWrites;
        if(!sim.blackout)cmd=(cmd&~4)|(on?4:0);
        return old;
    }
    void setMemoryEnable(bool on){assert(on && (cmd&2));}
    static int index(UInt8 id){
        assert(id==16 || id==24 || id==36);return id==16?0:id==24?1:2;
    }
    IODeviceMemory *getDeviceMemoryWithRegister(UInt8 id){
        const int i=index(id);
        if(sim.loss==unsigned(4+i) && sim.now)return nullptr;
        return sim.badResource==i?nullptr:&resources[i];
    }
    IOMemoryMap *mapDeviceMemoryWithRegister(UInt8 id){
        const int i=index(id);if(sim.badMap==i)return nullptr;
        if(sim.badVirtual==i)maps[i].va=0;
        maps[i].retain();return &maps[i];
    }
    void balanced()const{
        assert(refs==1);
        for(int i=0;i<3;i++)assert(maps[i].refs==1 && resources[i].refs==1);
    }
};
