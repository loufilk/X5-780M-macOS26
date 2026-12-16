// SPDX-License-Identifier: MIT
#include <memory>
// Only this process's memory is exposed to the methods compiled from the overlay.
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#endif
#include "PhxNativeABI.h"
#include "PhxRange.h"
#include "X5Boot.hpp"
#include "X5Cp.h"
#include "X5Regions.h"
#include "X5Lease.hpp"
struct IOAccelPhxNativeClient;
#include "X5Idle.h"
#include "X5Progress.h"
#include "X5Binding.h"
#include "X5MesOwner.hpp"
#include "X5Queues.hpp"
#include "X5Pci.hpp"
#include "PhxGpuQueue.h"
#include "X5Phoenix.hpp"
#include "X5Submission.hpp"
#include "Frame.inc"
// Nanosecond host clock. Simulated scheduling delays consume the same budget.
static uint64_t fakeTime=1,preempt=0,spins=0,sleeps=0;
static int gHangMs=3000,gHangKills=0;
static void OSIncrementAtomic(int *p){assert(p==&gHangKills);++*p;}
static void nanoseconds_to_absolutetime(uint64_t t,uint64_t *out){*out=t;}
static uint64_t mach_absolute_time(){return fakeTime;}
static void absolutetime_to_nanoseconds(uint64_t t,uint64_t *out){*out=t;}
template<typename... A> static void IOLog(A...){}
enum IOReturn {kIOReturnSuccess,kIOReturnNotReady,kIOReturnBadArgument,kIOReturnNotPermitted,
    kIOReturnExclusiveAccess,kIOReturnTimeout,kIOReturnIOError,kIOReturnUnsupported,kIOReturnBusy,
    kIOReturnNotFound,kIOReturnNoResources,kIOReturnNoMemory,kIOReturnNotOpen,kIOReturnVMError,kIOReturnNotPrivileged};
#include "vm_memory.hpp"
#include "VmConstants.inc"
struct IOExternalMethodDispatch;
struct OSObject;
struct IOExternalMethodArguments {
    uint32_t scalarInputCount{},scalarOutputCount{},structureInputSize{},structureOutputSize{};
    const void *structureInput{},*structureInputDescriptor{},*structureOutputDescriptor{};
    void *structureOutput{};
    const uint64_t *scalarInput{};
    uint64_t *scalarOutput{};
};
#define bcopy(a,b,n) memcpy(b,a,n)
struct IOLock {
    bool held=false;
    // Deterministic interleaving point for a close while a waiter is polling.
    bool *flip=nullptr;
    unsigned skip=0;
};
static void IOLockLock(IOLock *x){
    assert(!x->held);x->held=true;
    if(x->flip && !x->skip){*x->flip=true;x->flip=nullptr;}
    else if(x->flip)--x->skip;
}
static void IOLockUnlock(IOLock *x){assert(x->held);x->held=false;}
// Simulate a completed GPU write while the caller is not scheduled.
static uint32_t *onDelay=nullptr;
static uint64_t delayedSeq=0;
static void delayedFence(){
    if(onDelay){
        onDelay[0]=uint32_t(delayedSeq);
        onDelay[1]=uint32_t(delayedSeq>>32);
        onDelay=nullptr;
    }
}
static void IOSleep(unsigned ms){fakeTime+=uint64_t(ms)*1000000+preempt;++sleeps;delayedFence();}
static void IODelay(unsigned us){fakeTime+=uint64_t(us)*1000+preempt;++spins;delayedFence();}
#include "Wait.inc"
#define bzero(p,n) memset(p,0,n)
struct Memory {
    std::vector<uint32_t> data;
    explicit Memory(uint32_t length=84*X5_MIB):data(length/4){}
    uint64_t getPhysicalAddress()const{return 0x900000000ull;}
    size_t getLength() const{return data.size()*4;}
    uintptr_t getVirtualAddress(){return reinterpret_cast<uintptr_t>(data.data());}
    uint32_t &at(uint64_t off){assert(!(off&3) && off/4<data.size());return data[off/4];}
};

using UInt32=uint32_t;
using IOOptionBits=uint32_t;
static void IORWLockRead(IOLock *p){IOLockLock(p);}
static void IORWLockUnlock(IOLock *p){IOLockUnlock(p);}
struct IOService {
    uint16_t configRead16(int){return 6;}
    bool removed=false;
    void removeProperty(const char *name){
        assert(!strcmp(name,"nmxgpu-claimed"));removed=true;
    }
};
static constexpr auto kIOPMAckImplied=kIOReturnSuccess,IOPMAckImplied=kIOReturnSuccess;
static constexpr int kIOPCIConfigCommand=4;
static void IORWLockWrite(IOLock *p){IOLockLock(p);}
struct PhxBringup {
    IOService provider,*pci=&provider;
    uint64_t fbAperPhys=0x900000000ull;
    bool x5Identity()const{return live;}
    bool x5WindowsValid()const{return live;}
    mutable unsigned flushChecks=0;
    unsigned shiftAt=0;
    bool x5FlushWindow(uint32_t &n)const{
        n=++flushChecks==shiftAt?2048u:1024u;
        return live;
    }
    void x5ArmTick(){assert(lifecycle.held && !isSleeping && !hangCall);hangCall=true;}
    void x5CancelTick(){assert(lifecycle.held && isSleeping && hangCall);hangCall=false;}
    uint64_t publishedEpoch=1;
    unsigned waiting=0;
    bool drainFailed=false,heldWake=false;

    IOLock lifecycle;
    IOLock *lifecycleLock=&lifecycle;
    bool stopped=false;
    Memory *fbAper;
    explicit PhxBringup(Memory &m):fbAper(&m){}
    using GpuQueue=PhxGpuQueue;
    GpuQueue gq[2]{};
    uint64_t gSeq=0,x5Last[2]{};
    bool x5DmaSeen=false,queuePublished=false,hangCall=true,vmFaulted=false;
    phx_topology x5Topology{};
    uint64_t serviceID=1001,parentID=1004;
    uint64_t getRegistryEntryID(){return serviceID;}
    uint64_t x5ParentID(){return x5Mes.state()==X5_COMPLETE?parentID:0;}
    const phx_topology *capturedTopology()const{return gpuReady()?&x5Topology:nullptr;}
    Memory db{4096};
    Memory *doorbellMap=&db;
    IOLock gpu;
    IOLock *gpuLock=&gpu;
    uint32_t cp[X5_CP_COUNT]{},grbm=0x302c,grbm2=0,cpf=0;
    uint32_t scratch[2]{},rb=0x20,gb=0x242;
    bool isSleeping=false;
#include "VmFields.inc"
    ~PhxBringup(){for(auto &c:vm)for(auto *p:c.chunk)if(p)p->release();}
    bool isStopped()const{return stopped;}
    uint32_t ack=0;
    int driftOnBind=-1;
    bool dropFlush=false;
    Memory ctxRegs{0x3000*4};
    bool debug=false;
    bool debugEnabled()const{return debug;}
    IOReturn x5Video(const void *,uint64_t,const void *,uint32_t,bool){
        assert(false && "unmodeled video operation");return kIOReturnUnsupported;
    }
    uint32_t x5Mask()const{return x5Queues.bits();}
    uint64_t x5Epoch()const{return x5Queues.epoch();}
    bool x5Live(uint64_t t)const{return x5Queues.current(t);}
    bool vmHealthy()const{return !vmFaulted;}
    bool gpuReady() const{return x5Fw.sealed() && x5Start.ready() && x5Queues.ready();}
    IOLock mailbox;
    IOLock *smuLock=&mailbox;
    bool smuUsed=false,tmrSetUp=false,live=true,setupWrite=false;
    Memory *mmio=&ctxRegs;
    x5::VideoLease x5Lease;
    uint32_t hdpFlushDword=1024;
#include "SetupAccess.inc"
    uint64_t fbMcBase=0x8000000000ull,fbPhys=0x4a0000000ull,fbSize=512*X5_MIB,fbAperLen=256*X5_MIB;
    uint64_t ringMc{},ringOff{},cmdOff{},cmdMc{},fenceOff{},fenceMc{};
    uint64_t tmrOff{},tmrMc{},tmrSize{},fwBufOff{},fwBufMc{},fwBufSize{};
    uint32_t fenceCounter{},tail{},arg{},resp{},flushes{},posted{},startup{};
    unsigned aborts=0,abortedVmid=0;
    uint32_t rlcStatus=2;
    unsigned enters=0,exits=0;
    uint32_t requestedTmr=X5_TMR_LEN;
    mutable unsigned parameterReads=0;
    unsigned smuMessages=0;
    uint32_t versionReply=1;
    uint32_t reject=0,drop=0,enableReply=1,queries=0;
    uint32_t rejection=0x104;
    uint64_t pspStop=0,tmrStop=0;
    unsigned ringControlWrites=0;
    bool createTimeout=false;
    uint32_t control=PHX_MBOX_TOS_READY;
    uint64_t controlCost=0,smuCost=0;
    mutable unsigned controlReads=0,smuReads=0;
    x5::MesOwner x5Mes;
    x5::BootSession x5Fw;
    x5::Startup x5Start;
    x5::Queues x5Queues;
    mutable unsigned layoutReads=0;
    unsigned loseLayoutAt=0,moveAfter=0;
    bool x5Current(X5Layout &v,bool=false)const{
        v={fbMcBase,fbPhys,fbSize,fbAperLen};
        return ++layoutReads!=loseLayoutAt && live && x5_valid(v);
    }
    unsigned bootProperty=0,mesProperty=0;
    bool registryOnline=true;
    void setProperty(const char *name,uint64_t value,unsigned width){
        if(!strcmp(name,"phx-x5-wake-epoch")){assert(width==64);publishedEpoch=value;return;}
        if(!strcmp(name,"phx-x5-drain-pending")){assert(width==32);waiting=unsigned(value);return;}
        if(!strcmp(name,"phx-x5-drain-us")){assert(width==64);return;}
        if(!strcmp(name,"phx-hdp-flush-dword")){assert(width==32 && value==1024);return;}
        if(!strcmp(name,"phx-x5-tmr-stop")){
            assert(width==64 && value && !tmrStop);
            tmrStop=value;
            return;
        }
        if(!strcmp(name,"phx-x5-psp-stop")){
            assert(width==64 && value && !pspStop);
            pspStop=value;
            return;
        }
        if(!strcmp(name,"phx-x5-boot-state")){assert(width==32 && value<=3);bootProperty=value;return;}
        if(!strcmp(name,"phx-x5-mes-state")){assert(width==32 && value<=3);mesProperty=value;return;}
        if(!strcmp(name,"phx-topology-cu")){assert(width==32 && value==12);return;}
        if(!strcmp(name,"phx-topology-rb-mask")){assert(width==32 && value==13);return;}
        assert(!strcmp(name,"phx-x5-startup") && width==32 && value<=2);
        startup=uint32_t(value);
    }
    void setProperty(const char *name,bool value){
        if(!strcmp(name,"phx-x5-online")){assert(!value || (!isSleeping && hangCall));registryOnline=value;return;}
        if(!strcmp(name,"phx-x5-wake-held")){heldWake=value;return;}
        if(!strcmp(name,"phx-x5-drain-failed")){drainFailed=value;return;}
        if(!strcmp(name,"phx-x5-drain-unmapped") || !strcmp(name,"phx-x5-start-interrupted") ||
           !strcmp(name,"phx-x5-drain-timeout")){assert(isSleeping);return;}
        assert(!strcmp(name,"phx-x5-queues-ready") && (value?!queuePublished:isSleeping));
        queuePublished=value;
    }
    void hdpFlush(){++flushes;}
    uint32_t rreg(uint32_t reg)const{
        if(setupWrite){assert(gpuLock->held && lifecycle.held);return mmio->at(reg*4);}
        if(gpuLock->held){
            const int slot=x5_cp_slot(reg);
            if(slot>=0)return cp[slot];
            switch(reg){
            case 0x2004:return grbm;
            case 0x2002:return grbm2;
            case 0x2087:return cpf;
            case kRegRlcSafeMode:return rlcStatus;
            case kRegInvEng17Ack:return ack;
            case 0xc040:case 0xc041:return scratch[reg-0xc040];
            case 0x1260+0x13dd:return rb;
            case 0x1260+0x13de:return gb;
            case 0x1260+0xfe9:case 0xfb92:case 0xfb94:return 0;
            default:assert(false);
            }
        }
        assert(smuLock->held);
        switch(reg){
        case PHX_PSP_C2PMSG_64:++controlReads;fakeTime+=controlCost;return control;
        case PHX_PSP_C2PMSG_67:return tail;
        case PHX_SMU_RESP_REG:++smuReads;fakeTime+=smuCost;return resp;
        case PHX_SMU_ARG_REG:++parameterReads;return arg;
        default:assert(false);return 0;
        }
    }
    void wreg(uint32_t reg,uint32_t val){
        if(setupWrite){
            assert(gpuLock->held && lifecycle.held && mmio!=&ctxRegs);
            mmio->at(reg*4)=val;
            if(x5_cp_slot(reg)>=0)cp[x5_cp_slot(reg)]=val;
            return;
        }
        if(gpuLock->held){
            if(reg==kRegRlcSafeMode){
                assert(!vmHealthy() && (val==3 || val==1));
                if(val==3)++enters;else ++exits;
                return;
            }
            if(reg==kRegSqCmd){
                assert(!vmHealthy() && (val&0x0fffffff)==0x93 && enters==exits+1);
                ++aborts;abortedVmid=val>>28;
                return;
            }
            assert(reg>=0x28e8 && reg<=0x29b2);
            ctxRegs.at(reg*4)=val;
            if(reg==kRegInvEng17Req && driftOnBind>=0){
                fbAper->at(gq[driftOnBind/2].wbOff+16+4*(driftOnBind%2))^=0x80000000u;
                driftOnBind=-1;
            }
            if(reg==kRegInvEng17Req)ack=dropFlush?UINT32_MAX:val&0xffff;
            return;
        }
        assert(smuLock->held);
        switch(reg){
        case PHX_PSP_C2PMSG_69:assert(val==uint32_t(ringMc));break;
        case PHX_PSP_C2PMSG_70:assert(val==uint32_t(ringMc>>32));break;
        case PHX_PSP_C2PMSG_71:assert(val==PHX_PSP_RING_SIZE);break;
        case PHX_PSP_C2PMSG_64:
            assert(val==(PHX_PSP_RING_TYPE_KM<<16) || val==PHX_GFX_CTRL_CMD_ID_DESTROY_RINGS);
            ++ringControlWrites;
            control=createTimeout?0:PHX_MBOX_TOS_READY;break;
        case PHX_PSP_C2PMSG_67:
            if(!fenceCounter){assert(!val);tail=0;break;}
            doorbell(val);break;
        case PHX_SMU_ARG_REG:arg=val;break;
        case PHX_SMU_RESP_REG:resp=val;break;
        case PHX_SMU_MSG_REG:
            ++smuMessages;
            resp=val==0x16?enableReply:versionReply;
            if(val==2 || val==3)arg=0x5300+val;
            break;
        default:assert(false);
        }
    }
    void doorbell(uint32_t next){
        assert(next==(tail+16)%1024 && flushes==posted+1);
        PhxGfxRbFrame f{};
        memcpy(&f,&fbAper->at(ringOff+4*tail),sizeof f);
        assert(f.fence_value==fenceCounter && f.fence_value==posted+1);
        assert((f.cmd_buf_addr_lo|(uint64_t(f.cmd_buf_addr_hi)<<32))==cmdMc);
        assert((f.fence_addr_lo|(uint64_t(f.fence_addr_hi)<<32))==fenceMc);
        assert(fbAper->at(fenceOff)==0);
        const auto *cmd=&fbAper->at(cmdOff);
        const auto *u=cmd+7;
        const unsigned id=cmd[PHX_PSP_CMD_HDR_CMD_ID_OFFSET/4];
        if(posted<queries){
            assert(id==0x50+posted%2);
            for(int j=0;j<14;j++)assert(!u[j]);
        }else{
            unsigned i=posted-queries;
            assert(i<20 && id==(i==0?0x20u:i==1?5u:i==19?0x21u:6u));
            if(i==0 || i==1){
                X5Layout layout{};
                assert(x5Current(layout) && x5_psp(layout,id,u,6));
            }else if(i!=19){
                const auto p=x5::payloads[i-1];
                assert(x5_qword(u)==fwBufMc+p.offset && u[2]==p.size && u[3]==p.kind);
            }
            for(unsigned j=i==19?0:i>=2?4:6;j<14;j++)assert(!u[j]);
        }
        ++posted;
        tail=next;
        fbAper->at(cmdOff+PHX_PSP_GFX_RESP_OFFSET)=posted==reject?rejection:0;
        if(id==0x20)fbAper->at(cmdOff+PHX_PSP_GFX_RESP_OFFSET+16)=requestedTmr;
        if(posted==drop){
            // Poison every response slot before simulating a missing fence.
            fbAper->at(cmdOff+PHX_PSP_GFX_RESP_OFFSET+8)=0xdecafbad;
            fbAper->at(cmdOff+PHX_PSP_GFX_RESP_OFFSET+12)=0xbadd00d;
        }
        fbAper->at(fenceOff)=f.fence_value-(posted==drop);
        if(moveAfter==posted)fbPhys+=64*X5_MIB;
    }
#include "Decls.inc"
};
#include "Port.inc"
#include "queue_replay.hpp"
#include "client_replay.hpp"
#include "vm_replay.hpp"

using Inputs=std::vector<uint8_t>[18];
static IOReturn stage(PhxBringup &gpu,Inputs &bytes,unsigned i){
    auto p=x5::payloads[i];
    for(uint32_t n=0;n<p.size;){
        auto size=p.size-n;
        if(size>4096)size=4096;
        auto result=gpu.fwStage(p.offset+n,bytes[i].data()+n,size);
        if(result)return result;
        n+=size;
    }
    assert(!memcmp(&gpu.fbAper->at(gpu.fwBufOff+p.offset),bytes[i].data(),p.size));
    return kIOReturnSuccess;
}
static IOReturn boot(PhxBringup &g,Inputs &input,bool raw){
    uint64_t out[4]{};
    auto r=g.pspRing(1,X5_RING_OFF,out);
    if(r)return r;
    assert(g.startup==1 && out[1]==g.fbMcBase+X5_RING_OFF);
    for(unsigned j=0;j<g.queries;j++)if((r=g.pspSubmit(0x50+j%2,out)))return r;
    if((r=stage(g,input,0)))return r;
    auto toc=g.fbMcBase+X5_TOC_OFF,mc=g.fbMcBase+X5_TMR_OFF,pa=g.fbPhys+X5_TMR_OFF;
    const uint32_t table[]={uint32_t(toc),uint32_t(toc>>32),0x900,0,0,0};
    if((r=g.pspRaw(0x20,table,out)))return r;
    const uint32_t tmr[]={uint32_t(mc),uint32_t(mc>>32),X5_TMR_LEN,2,uint32_t(pa),uint32_t(pa>>32)};
    if((r=raw?g.pspRaw(5,tmr,out):g.pspCtl(1,X5_TMR_LEN,out)))return r;
    assert(g.tmrSetUp);
    for(unsigned i=1;i<18;++i){
        if((r=stage(g,input,i)))return r;
        const auto p=x5::payloads[i];
        if((r=g.loadIpFw(p.kind,p.offset,p.size,out)))return r;
    }
    if((r=g.pspCtl(2,0,out)))return r;
    uint32_t status=0,a=0;
    assert(g.x5Fw.begin(&g));
    for(unsigned msg:{3,2,0x16}){
        if((r=g.smuMessage(msg,msg==0x16,&status,&a)))return r;
        assert(g.x5Fw.acknowledge(&g,msg,msg==0x16,status,a));
    }
    assert(g.x5Fw.seal(&g,g.x5Start.ready()));
    assert(status==1 && g.startup==2 && g.x5Start.ready() && g.posted==20+g.queries);
    assert(g.pspRing(2,0,out)==kIOReturnNotPermitted);
    return kIOReturnSuccess;
}
static void ownership(Memory &memory){
    for(unsigned checkpoint=1;checkpoint<=6;checkpoint++){
        auto t=std::make_unique<PhxBringup>(memory);
        t->shiftAt=checkpoint;
        uint64_t out[4]{};
        assert(t->pspRing(1,X5_RING_OFF,out)==kIOReturnNotReady);
        assert(t->ringControlWrites==(checkpoint>=5) && !t->mailbox.held && !t->posted);
        assert(out[0]==(checkpoint<=2?0u:UINT32_MAX));
    }
    for(unsigned checkpoint=1;checkpoint<=3;checkpoint++){
        auto t=std::make_unique<PhxBringup>(memory);
        t->shiftAt=checkpoint;
        t->smuUsed=true;t->resp=1;
        uint32_t code=1,arg=1;
        assert(t->smuMessage(2,0,&code,&arg)==kIOReturnNotReady);
        assert(!t->mailbox.held && !t->parameterReads && !code && !arg && t->smuMessages==(checkpoint==3));
    }
    for(unsigned checkpoint=1;checkpoint<=5;checkpoint++){
        auto t=std::make_unique<PhxBringup>(memory);
        t->queries=1;
        uint64_t out[4]{};
        assert(t->pspRing(1,X5_RING_OFF,out)==kIOReturnSuccess);
        t->shiftAt=t->flushChecks+checkpoint;
        assert(t->pspSubmit(0x50,out)==kIOReturnNotReady);
        assert(!t->mailbox.held && t->posted==(checkpoint>3));
        if(checkpoint>=3)assert(t->x5Start.step()==x5::Startup::Step::Failed);
    }
    puts("14 HDP changes across PSP creation, SMU and GPCOM contained");
}
static void deadlines(Memory &memory){
    uint64_t out[4]{};
    for(int delta:{-1,0,1}){
        auto one=std::make_unique<PhxBringup>(memory);
        auto &t=*one;
        IOLockLock(t.smuLock);
        t.controlCost=t.smuCost=uint64_t(2000000000ll+delta);
        assert(t.pspWaitTos(2000)==(delta<0) && t.controlReads==1);
        t.resp=1;
        assert(t.smuPoll()==unsigned(delta<0) && t.smuReads==1);
        t.control=UINT32_MAX;t.controlCost=0;
        assert(!t.pspWaitTos(2000) && t.controlReads==2);
        t.smuCost=0;t.resp=0;
        preempt=2000000000ull;
        assert(!t.smuPoll() && t.smuReads==2);
        preempt=0;
        IOLockUnlock(t.smuLock);
        auto two=std::make_unique<PhxBringup>(memory);
        auto &delayed=*two;
        delayed.drop=delayed.queries=1;
        assert(!delayed.pspRing(1,X5_RING_OFF,out));
        onDelay=&memory.at(delayed.fenceOff);delayedSeq=1;
        preempt=uint64_t(5000000000ll+delta-25000);
        auto r=delayed.pspSubmit(0x50,out);
        preempt=0;
        assert(!onDelay && delayed.posted==1 && !delayed.mailbox.held);
        if(delta<0)assert(!r && out[0]==0 && out[2]==0xdecafbad);
        else {
            assert(r==kIOReturnTimeout && out[0]==UINT32_MAX && !out[2] && !out[3]);
            assert(delayed.x5Start.step()==x5::Startup::Step::Failed && !delayed.pspStop);
        }
    }
    puts("PSP, SMU and GPCOM deadlines checked at -1, 0 and +1 ns");
}
static void failures(Memory &memory,Inputs &input){
    using Step=x5::Startup::Step;
    uint64_t out[4]{};
    for(unsigned i=1;i<=21;i++){
        for(bool lost:{false,true}){
            PhxBringup g(memory);
            if(i==21)g.enableReply=lost?0:0xff;
            else if(lost)g.drop=i;
            else g.reject=i;
            assert(boot(g,input,i%2)==(lost?kIOReturnTimeout:kIOReturnIOError));
            assert(g.posted==(i>20?20:i) && !g.mailbox.held && g.startup==1);
            assert(!g.x5Start.ready() && g.x5Start.step()==Step::Failed);
            assert(g.pspCtl(2,0,out)==kIOReturnNotReady);
            assert(g.pspRing(2,0,out)==kIOReturnNotPermitted && g.ringControlWrites==1);
            assert(g.pspRing(1,X5_RING_OFF,out)==kIOReturnExclusiveAccess);
            const auto ring=g.ringMc,cmd=g.cmdMc;
            assert(!g.setPowerState(0,g.pci) && !g.setPowerState(1,g.pci));
            assert(g.drainFailed && g.heldWake && !g.publishedEpoch && !g.registryOnline);
            assert(g.isSleeping && !g.hangCall && !g.gpuReady() && g.pci->removed);
            assert(ring && cmd && g.ringMc==ring && g.cmdMc==cmd && g.x5Start.step()==Step::Failed);
        }
    }
    puts("Power loss after 42 command failures preserved PSP state");
    PhxBringup g(memory);
    g.live=false;
    assert(g.pspRing(1,X5_RING_OFF,out)==kIOReturnNotReady && !g.ringMc);
    for(unsigned loss=1;loss<=3;loss++){
        PhxBringup changing(memory);
        changing.loseLayoutAt=loss;
        auto &ring=memory.at(X5_RING_OFF);
        auto &cmd=memory.at(X5_RING_OFF+PHX_PSP_CMD_REL);
        ring=0xaabbccdd;cmd=0x7ab123cd;
        assert(changing.pspRing(1,X5_RING_OFF,out)==kIOReturnNotReady);
        assert(!changing.mailbox.held && !changing.posted && !changing.cmdMc);
        assert(changing.x5DmaSeen==(loss==3) && changing.ringControlWrites==(loss==3));
        assert(cmd==0x7ab123cd);
        if(loss<3)assert(ring==0xaabbccdd);
        else assert(changing.x5Start.step()==Step::Failed && changing.ringMc);
    }
    g.live=true;g.control=0;
    memory.at(X5_RING_OFF)=0xdeadbeef;
    assert(g.pspRing(1,X5_RING_OFF,out)==kIOReturnNotReady && !g.ringMc);
    g.control=PHX_MBOX_TOS_READY;g.createTimeout=true;
    assert(!g.x5DmaSeen && memory.at(X5_RING_OFF)==0xdeadbeef);
    assert(g.pspRing(1,X5_RING_OFF,out)==kIOReturnTimeout && g.ringMc && g.x5DmaSeen);
    assert(g.x5Start.step()==Step::Failed && !g.mailbox.held && !g.posted);
    assert(g.pspRing(2,0,out)==kIOReturnNotPermitted && g.ringControlWrites==1 && g.ringMc);
    assert(g.pspRing(1,X5_RING_OFF,out)==kIOReturnExclusiveAccess);
    {
        PhxBringup unused(memory);
        assert(!unused.pspRing(1,X5_RING_OFF,out) && !unused.fenceCounter);
        assert(!unused.pspRing(2,0,out) && unused.ringControlWrites==2 && !unused.ringMc);
    }
    g.smuUsed=true;
    uint32_t status=0,a=0;
    assert(g.smuMessage(2,0,&status,&a)==kIOReturnBusy && !g.mailbox.held);
    for(uint32_t reply: {0u,0xfeu,0xffu,UINT32_MAX,1u}){
        PhxBringup t(memory);
        t.versionReply=reply;
        uint32_t value=0x1234,code=0x5678;
        const auto rc=t.smuMessage(3,0,&code,&value);
        assert(rc==(!reply?kIOReturnTimeout:reply==UINT32_MAX?kIOReturnIOError:kIOReturnSuccess));
        assert(code==(reply==UINT32_MAX?0:reply) && value==(reply==1?0x5303u:0u));
        assert(!t.mailbox.held && t.parameterReads==(reply==1) && t.smuMessages==1);
        if(!reply || reply==UINT32_MAX){
            assert(t.smuMessage(2,0,&code,&value)==(reply?kIOReturnIOError:kIOReturnBusy));
            assert(!code && !value && !t.mailbox.held && !t.parameterReads && t.smuMessages==1);
        }
    }
    puts("Five SMU response classes and two blocked follow-ups");
    deadlines(memory);
    ownership(memory);
    {
        PhxBringup delayed(memory);
        delayed.drop=1;
        delayed.queries=1;
        assert(delayed.pspRing(1,X5_RING_OFF,out)==kIOReturnSuccess && delayed.x5DmaSeen);
        preempt=6100000000ull;
        assert(delayed.pspSubmit(0x50,out)==kIOReturnTimeout);
        assert(out[0]==UINT32_MAX && out[1]==6100025 && !out[2] && !out[3] && !delayed.mailbox.held);
        assert(delayed.pspSubmit(0x50,out)==kIOReturnNotReady && !delayed.pspStop);
        assert(delayed.posted==1 && delayed.x5Start.step()==Step::Failed);
    }
    g.control=0;
    preempt=0;
    IOLockLock(g.smuLock);
    auto before=fakeTime;
    const auto previous=sleeps;
    assert(!g.pspWaitTos(2000) && fakeTime-before==2000000000ull);
    assert(sleeps-previous>1900);
    before=fakeTime;
    const auto busy=spins;
    preempt=3000000000ull;
    assert(!g.smuPoll() && spins-busy==1 && fakeTime-before==3000025000ull);
    preempt=0;
    before=fakeTime;
    g.resp=1;
    assert(g.smuPoll()==1 && fakeTime==before);
    IOLockUnlock(g.smuLock);
    puts("42 command failures, 4 setup failures and preempted mailbox waits contained");
}
static void readInputs(Inputs &input){
#ifdef _WIN32
    assert(_setmode(_fileno(stdin),_O_BINARY)!=-1);
#endif
    for(unsigned i=0;i<18;i++){
        auto &p=input[i];p.resize(x5::payloads[i].size);
        assert(fread(p.data(),1,p.size(),stdin)==p.size());
    }
    assert(fgetc(stdin)==EOF);
}
int main(){
    Memory aperture;
    Inputs input;
    readInputs(input);
    failures(aperture,input);
    for(unsigned i=0;i<2;i++){
        PhxBringup g(aperture);
        if(i){g.queries=127;g.fbPhys+=0x200000000ull;g.fbMcBase+=0x100000000ull;}
        uint64_t state[X5_MES_WORDS]{};
        assert(g.mesState(&g,1,state)==kIOReturnNotReady);
        assert(boot(g,input,i)==kIOReturnSuccess);
        assert(!g.mesState(&g,0,state) && x5_mes_state(state,1,X5_IDLE,0));
        assert(g.mesState(&g,2,state)==kIOReturnNotReady);
        assert(!g.mesState(&g,1,state) && x5_mes_state(state,1,X5_RESERVED,0));
        assert(g.mesState(&input,1,state)==kIOReturnExclusiveAccess);
        g.x5Mes.release(&input);
        assert(g.x5Mes.held(&g));
        assert(!g.mailbox.held);
        uint8_t page[1025]{};
        page[1]=99;
        assert(g.mesUpload(&input,X5_GART_PT,page+1,4)==kIOReturnNotPermitted);
        assert(g.mesUpload(&g,X5_GART_PT-4,page,8)==kIOReturnBadArgument);
        assert(!g.mesUpload(&g,X5_GART_PT,page+1,1024));
        assert(aperture.at(X5_GART_PT)==99);
        queues(g,i);
        assert(g.mesUpload(&g,X5_GART_PT,page+1,4)==kIOReturnNotPermitted);
        g.x5Mes.release(&g);
        assert(!g.mesState(&g,0,state) && x5_mes_state(state,1,X5_COMPLETE,3));
        assert(g.mesState(&g,1,state)==kIOReturnNotReady);
        clientTest(g,i);
        watchdogIdle(g,i);
        vmTest(g);
    }
    for(int part=0;part<4;part++){
        auto instance=std::make_unique<PhxBringup>(aperture);
        auto &g=*instance;
        assert(!boot(g,input,false));
        uint64_t state[X5_MES_WORDS]{};
        assert(!g.mesState(&g,1,state));
        adopt(g,0);adopt(g,1);
        assert(g.vmidAlloc()==1);
        const auto &q=g.gq[part/2];
        const auto p=q.wptr,seq=g.gSeq,door=read64(g.db,q.dbByte);
        const auto at=q.ringOff+4*(p%q.ringDw);
        const auto old=aperture.at(at);
        const auto tail=q.tail;
        uint64_t va=0x20000,ticket=UINT64_MAX;
        uint32_t count=16;
        g.driftOnBind=part;
        assert(g.gpuSubmit(1,part/2,&va,&count,1,&ticket)==kIOReturnIOError);
        assert(g.driftOnBind<0 && !g.registryOnline && !g.gpuLock->held && !g.vmHealthy());
        assert(ticket==UINT64_MAX && g.gSeq==seq && q.wptr==p && q.tail==tail);
        assert(read64(g.db,q.dbByte)==door && aperture.at(at)==old);
        assert(g.gpuSubmit(1,!(part/2),&va,&count,1,&ticket)==kIOReturnNotReady);
        aperture.at(q.wbOff+16+4*(part%2))^=0x80000000u;
    }
    puts("4 VMID bind write shadow changes quarantined before publication");
    for(unsigned which=0;which<2;which++){
        PhxBringup g(aperture);
        assert(!boot(g,input,false));
        uint64_t state[X5_MES_WORDS]{};
        assert(!g.mesState(&g,1,state));
        adopt(g,0);adopt(g,1);
        assert(g.vmidAlloc()==1);
        IOAccelPhxNativeClient c(g);
        {
            IOExternalMethodArguments a{};
            uint64_t token=X5_BIND_V1,info[X5_BIND_LEN]{},same[X5_BIND_LEN]{};
            a.scalarInputCount=1;a.scalarInput=&token;a.scalarOutput=info;a.scalarOutputCount=X5_BIND_LEN;
            assert(!c.doX5Binding(&a) && x5_binding_valid(info) && info[X5_B_PARENT]==1004 &&
                   info[X5_B_SERVICE]==1001 && info[X5_B_RB]==13);
            memcpy(same,info,sizeof same);
            for(unsigned j=0;j<X5_BIND_LEN;j++){
                same[j]^=1;assert(!x5_binding_same(info,same));same[j]^=1;
            }
            auto held=[&]{
                memset(info,0,sizeof info);assert(c.doX5Binding(&a)!=kIOReturnSuccess);
                for(auto v:info)assert(!v);
            };
            --a.scalarOutputCount;held();++a.scalarOutputCount;
            ++token;held();--token;
            c.hello=false;held();c.hello=true;
            c.closing=true;held();c.closing=false;
            ++c.x5Opened;held();--c.x5Opened;
            g.parentID=0;held();g.parentID=g.serviceID;held();g.parentID=1004;
            g.x5Topology.subdevice^=1;held();g.x5Topology.subdevice^=1;
            assert(!c.doX5Binding(&a) && x5_binding_same(info,same));
            if(!which)puts("11 connection fields and 8 rejected binding queries");
        }
        {
            uint64_t version=X5_IDLE_V1,idle[X5_I_COUNT]{};
            IOExternalMethodArguments a{};
            a.scalarInput=&version;a.scalarInputCount=1;a.scalarOutput=idle;a.scalarOutputCount=X5_I_COUNT;
            c.privileged=true;g.debug=true;
            auto read=[&](){assert(!c.doIdleSample(&a));return x5_idle_class(idle,g.x5Epoch());};
            auto held=[&](){
                memset(idle,0,sizeof idle);
                assert(c.doIdleSample(&a)!=kIOReturnSuccess && !idle[0] && !g.gpuLock->held);
            };
            const auto flush=g.flushes;
            assert(read()==X5_I_IDLE);
            x5::IdleWindow window{};
            assert(window.add(idle,g.x5Epoch()));
            g.grbm=0xa800302c;g.grbm2=0x1000000c;g.cpf=0x88000001;
            assert(read()==X5_I_BUSY && window.add(idle,g.x5Epoch()));
            g.grbm=0x302c;g.grbm2=0;
            for(unsigned mask:{1u,0x08000000u,0x40000000u,0x80000000u}){
                g.cpf=mask;assert(read()==X5_I_BUSY);
            }
            g.cpf=0;g.grbm2=0x10000000;assert(read()==X5_I_BUSY);
            g.grbm2=0;g.grbm=UINT32_MAX;held();g.grbm=0;held();g.grbm=0x302c;
            ++c.x5Opened;held();--c.x5Opened;
            version^=1;held();version^=1;
            c.privileged=false;held();c.privileged=true;
            g.debug=false;held();g.debug=true;
            c.hello=false;held();c.hello=true;
            for(auto &r:g.cp){r^=1;held();r^=1;}
            assert(read()==X5_I_IDLE);
            idle[X5_I_GFX]=idle[X5_I_SEQUENCE]=2;
            assert(x5_idle_class(idle,g.x5Epoch())==X5_I_PENDING && window.add(idle,g.x5Epoch()));
            idle[X5_I_GFX_DONE]=2;
            for(unsigned j=0;j<13;++j){
                if(j==8)idle[X5_I_GFX]=idle[X5_I_GFX_DONE]=idle[X5_I_SEQUENCE]=3;
                assert(window.add(idle,g.x5Epoch()));
            }
            assert(!window.add(idle,g.x5Epoch()) && window.longest==8 && window.streak==5 &&
                   window.idle==14 && window.pending==1 && window.busy==1 && g.flushes==flush);
            idle[X5_I_CMP_DONE]=UINT64_MAX;assert(!x5_idle_class(idle,g.x5Epoch()));
            c.privileged=false;g.debug=false;
            if(!which)puts("CP idle, busy and pending observations validated without writes");
        }
        uint64_t va=0x20000,word=0,out[3]={91,92,93};
        uint32_t dw=4;
        auto seq=post(g,which,&va,&dw,1);
        c.lastSeq=c.emitted=seq;
        const auto binding=g.hwv[0].binding;
        ++g.hwv[0].binding;
        fakeTime+=3000000001ull;
        g.hangCheck();
        assert(!g.aborts && g.vmHealthy());
        g.hwv[0].binding=binding;
        g.isSleeping=true;g.hangCheck();
        g.isSleeping=false;g.stopped=true;g.hangCheck();g.stopped=false;
        assert(!g.aborts && g.vmHealthy());
        g.hangCheck();
        assert(g.aborts==1 && g.abortedVmid==8 && !g.vmHealthy());
        assert(g.enters==1 && g.exits==1);
        IOLockLock(g.gpuLock);
        assert(!g.killWaves(7) && !g.killWaves(16));
        for(uint32_t status : {1u, UINT32_MAX}){
            g.rlcStatus=status;
            assert(!g.killWaves(8) && g.aborts==1);
        }
        assert(g.enters==3 && g.exits==3);
        IOLockUnlock(g.gpuLock);
        complete(g,which,seq);
        fakeTime+=6000000000ull;
        g.hangCheck();
        assert(g.aborts==1 && !g.gpuRetired() && !g.vmidFree(1,seq));
        // A fault already present at entry blocks dispatch. A fault seen
        // after admission is reported by the waiting method itself.
        assert(c.wait(seq,out)==kIOReturnNotReady && out[0]==91 && out[1]==92 && out[2]==93);
        IOExternalMethodArguments lost{};
        uint64_t request[3]={seq,0,0};
        lost.scalarInputCount=lost.scalarOutputCount=3;
        lost.scalarInput=request;lost.scalarOutput=out;
        assert(c.doWaitSeq(&lost)==kIOReturnIOError && out[0]==91 && out[1]==92 && out[2]==93);
        assert(g.gpuSubmit(1,!which,&va,&dw,1,&word)==kIOReturnNotReady && !word);
    }
    puts("Both watchdog loss paths rejected delayed completion and retained VM ownership");
    puts("Posted and inspected both kernel PM4 routes, wrap and out-of-order retirement");
    puts("192 CP bit mutations rejected for each queue at adoption");
    puts("Late fence polls preserved user tickets and pending references");
    puts("128 write shadow faults blocked before VMID and ring changes");
    puts("2880 corrupt GFX preambles blocked before shadow, all 960 positions rechecked");
    puts("GFX-first rejected, per queue 192 bad scheduler bits and 18 bad stages rejected");
    puts("Two complete PSP and SMU replays passed in memory");
    return 0;
}
