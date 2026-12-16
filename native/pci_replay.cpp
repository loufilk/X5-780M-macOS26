// SPDX-License-Identifier: MIT
#include "pci_service.hpp"
struct IOAccelPhxNativeClient {
    unsigned refs=1,attempts=0;
    uint64_t lastSeq=0;
    IOAccelPhxNativeClient *retiringNext=nullptr;
    IOLock local,*lock=&local;
    bool canFree=false;
    void retain(){++refs;}
    void release(){assert(refs && !lock->held);--refs;}
    bool releaseResources(){
        assert(watchedGpu && !watchedGpu->held && lock->held);
        ++attempts;
        return canFree;
    }
};
struct PhxBringup:IOService {
    IOPCIDevice *pci{};
    IOMemoryMap *mmio{},*fbAper{},*doorbellMap{};
    IORWLock *lifecycleLock{};
    IOLock *gpuLock{},*smuLock{};
    uint64_t fbAperLen{},fbAperPhys{},fbMcBase{},fbPhys{},fbSize{};
    bool debug{},x5VideoAllowed{},isSleeping{},stopped{},hangStop{},x5DmaSeen{};
    uint32_t hdpFlushDword{};
    x5::Queues x5Queues;
    x5::BootSession x5Fw;
    x5::MesOwner x5Mes;
    x5::VideoLease x5Lease;
    uint64_t ringMc{},gSeq{},x5Last[2]{};
    bool vmFaulted{};
    bool vmHealthy()const{return !vmFaulted;}
    IOReturn setPowerState(unsigned long,IOService *);
    thread_call_t hangCall{};
    IOBufferMemoryDescriptor *sysBuf{};
    struct VmCtx {IOBufferMemoryDescriptor *chunk[2]{};unsigned hw{};} vm[2]{};
    struct HwVmid {unsigned ctx{},binding{};uint64_t lastSeq{},lastUse{};} hwv[2]{};
    struct Queue {bool ready;uint64_t fence;} gq[2]{};
    unsigned checks=0,reaps=0;
    bool parkDuringCheck=false;
    void x5ArmTick();
    void x5CancelTick();
    static void hangTick(void *,void *);
    void hangCheck(){++checks;if(parkDuringCheck)isSleeping=true;}
    IOAccelPhxNativeClient *retiringClients=nullptr;
    void deferClient(IOAccelPhxNativeClient *);
    void reapClients();
    uint64_t gpuRetiredLocked(){
        assert(gpuLock->held && vmHealthy() && !isStopped() && !isSleeping);
        ++reaps;
        return gSeq;
    }
    bool isStopped() const{return stopped;}
    uint64_t rawFence(const Queue &q)const{
        assert(gpuLock->held && lifecycleLock->held && isSleeping);
        ++sim.fenceReads;
        sim.now+=sim.fenceDelay;
        if(sim.now<sim.readyAt)return 0;
        return q.fence;
    }
    void clearRing(){ringMc=0;setProperty("phx-x5-startup",0ull,32);}
    uint32_t rreg(uint32_t k)const{
        assert(mmio && fbAper && doorbellMap && pci && !pci->isInactive() && (pci->cmd&2));
        assert((k+1ull)*4<=mmio->getLength());
        if(++sim.reads==sim.badRead)return UINT32_MAX;
        if(sim.reads==sim.loseOnRead)sim.now=1;
        if(sim.reads==sim.flushMoveAt)sim.flush=0x2000;
        switch(k){
        case PHX_MMMC_VM_FB_LOCATION_BASE:return 0x800;
        case PHX_MMMC_VM_FB_LOCATION_TOP:return 0x80f;
        case PHX_MMMC_VM_FB_OFFSET:return 0x200;
        case PHX_NBIO_REMAP_HDP_MEM_FLUSH_CNTL:return sim.flush;
        default:assert(false);return UINT32_MAX;
        }
    }
    #include "Windows.inc"
    bool start(IOService *);
    void stop(IOService *);
    void free();
    bool readFbLayout();
};
#include "Service.inc"
static unsigned rejected,accepted;
static void attempt(IOPCIDevice &dev,bool allow=false,IOService *other=nullptr,unsigned writes=0){
    const auto before=dev.cmd;
    dev.props.clear();
    PhxBringup driver;
    auto *provider=other?other:&dev;
    assert(driver.start(provider)==allow);
    if(allow){
        assert(sim.published==1 && sim.events==1 && sim.pm && (dev.cmd&6)==6);
        assert(driver.props.at("phx-x5-registry")==X5_REGISTRY_V1 && driver.props.at("phx-x5-online"));
        assert(driver.props.at("phx-x5-layout")==X5_LAYOUT_V1);
        assert(driver.props.at("phx-x5-plan")==X5_PLAN_VERSION);
        assert(!driver.props.at("phx-x5-queues-ready") && !driver.props.at("phx-x5-startup"));
        assert(driver.hdpFlushDword==0x400 && dev.props.at("VRAM,totalMB")==256);
        assert(sim.configWrites==((before&4)?0u:1u));
        assert(driver.props.at("phx-pci-cmd-before")==before && driver.props.at("phx-pci-cmd-after")==dev.cmd);
        driver.stop(provider);driver.stop(provider);
        assert(dev.cmd==before && sim.configWrites==((before&4)?0u:2u));
        ++accepted;
    }else{
        assert(!sim.published && !sim.events && sim.configWrites==writes);
        if(sim.loseOnRead)assert(sim.reads==sim.loseOnRead);
        assert(dev.cmd==before && !dev.props.count("model") && !dev.props.count("VRAM,totalMB"));
        ++rejected;
    }
    driver.free();dev.balanced();
    assert(!sim.live && !sim.pm);
    sim={};
}
static void control_test(){
    IOPCIDevice dev;PhxBringup g;
    assert(g.start(&dev) && g.x5ControlReady());
    for(unsigned k=1;k<=6;k++){
        sim.now=1;sim.loss=k;
        const auto old=sim.reads;
        assert(!g.x5ControlReady() && sim.reads==old);
        sim.now=0;
        sim.loseOnRead=sim.reads+2;
        assert(!g.x5ControlReady());
        sim.loseOnRead=sim.loss=0;sim.now=0;
        assert(g.x5ControlReady());
    }
    sim.flush=0x2000;
    assert(!g.x5ControlReady());
    sim.flush=0x1000;
    g.fbAperPhys+=4096;
    assert(!g.x5ControlReady());
    g.fbAperPhys-=4096;
    dev.cmd=2;
    assert(!g.x5ControlReady());
    dev.cmd=6;
    g.stop(&dev);g.free();dev.balanced();sim={};
    puts("15 runtime PCI ownership changes stopped setup");
}
static void pin_test(bool allocated){
    IOPCIDevice dev;PhxBringup service;
    assert(service.start(&dev) && dev.cmd==6);
    IOBufferMemoryDescriptor backing;
    if(allocated)service.sysBuf=&backing;
    else service.x5DmaSeen=true;
    service.stop(&dev);service.stop(&dev);
    assert(service.stopped && service.refs==2 && dev.refs==2 && !sim.pm && !service.hangCall);
    assert(dev.cmd==6 && sim.configWrites==1 && sim.live==3 && backing.refs==1);
    for(const auto &m:dev.maps)assert(m.refs==2);
    // Dispose only these in-memory stand-ins. There is no driver unpin method.
    for(auto &m:dev.maps)m.release();
    dev.release();service.release();IOLockFree(service.smuLock);IOLockFree(service.gpuLock);
    service.free();dev.balanced();assert(!sim.live);
    sim={};
}
static void sleep_case(unsigned mode){
    IOPCIDevice dev;PhxBringup d;
    assert(d.start(&dev));
    assert(d.x5Lease.claim(&dev));
    d.gSeq=3;
    for(unsigned i=0;i<2;i++){
        assert(d.x5Queues.accept(i));
        d.gq[i].ready=true;d.gq[i].fence=d.x5Last[i]=i+2;
    }
    d.props["phx-x5-queues-ready"]=1;
    if(mode==1)d.gq[0].fence=1;
    if(mode==2)d.gq[1].fence=UINT64_MAX;
    if(mode==3)dev.cmd=2;
    if(mode==4)d.ringMc=1;
    if(mode==5 || mode==6){
        assert(d.x5Mes.begin(&dev));
        if(mode==6)d.x5Mes.release(&dev);
    }
    assert(!d.setPowerState(0,&dev) && d.isSleeping && !*d.hangCall);
    assert(!d.props.at("phx-x5-online"));
    assert(!d.x5Lease.held(&dev) && !d.x5Queues.bits() && !d.props.at("phx-x5-queues-ready"));
    assert(!d.setPowerState(0,&dev) && !d.x5Queues.current(1));
    const bool failed=mode>=1 && mode<=6;
    assert(d.vmFaulted==failed && d.x5Queues.epoch()==(failed?0:2));
    assert(d.props.at("phx-x5-drain-failed")==failed);
    if(mode==1 || mode==2){
        assert(sim.now==20000000 && d.props.at("phx-x5-drain-pending")==mode);
    }else if(failed)assert(!sim.fenceReads);
    if(mode==7)sim.inactive=true;
    if(mode==8)dev.rev=0;
    if(mode==9)dev.cmd=0xffff;
    if(mode>=10 && mode<=12)dev.resources[mode-10].base+=4096;
    if(mode>=13 && mode<=17)sim.badRead=sim.reads+mode-12;
    if(mode==18)sim.flush=0;
    if(mode==19)sim.flush=3;
    if(mode==20)sim.flush=0x80000;
    if(mode==21)sim.flush=0x2000;
    unsigned before=sim.reads;
    assert(!d.setPowerState(1,&dev));
    if(mode && mode<=12)assert(sim.reads==before);
    if(mode && mode!=21){
        assert(d.isSleeping && d.props.at("phx-x5-wake-held") && !*d.hangCall);
        assert(!d.x5Queues.current(2));
        sim.inactive=false;dev.rev=0xba;dev.cmd=6;
        for(int i=0;i<3;i++)dev.resources[i].base=dev.maps[i].base;
        sim.flush=0x1000;sim.badRead=0;
        assert(!d.setPowerState(1,&dev));
    }
    assert(d.props.at("phx-x5-online")==!failed);
    assert(d.isSleeping==failed && *d.hangCall==!failed && d.x5Queues.current(2)==!failed);
    assert(!d.x5Queues.ready() && sim.events==(failed?1u:2u));
    assert(d.hdpFlushDword==(mode==21?0x800u:0x400u));
    d.stop(&dev);d.free();dev.balanced();assert(!sim.live && !sim.pm);
    sim={};
}
static void early_firmware(){
    for(unsigned mode=0;mode<11;++mode){
        IOPCIDevice dev;PhxBringup d;assert(d.start(&dev));
        auto &fw=d.x5Fw;
        assert(!d.ringMc && fw.begin(&dev));
        const unsigned ack=mode<8?mode%4:mode-8;
        const unsigned msg[]={3,2,0x16};
        for(unsigned i=0;i<ack;++i)assert(fw.acknowledge(&dev,msg[i],i==2,1,1));
        if(mode>=8)assert(!fw.acknowledge(&dev,msg[ack],ack==2,0,0));
        else if(mode>=4)fw.close(&dev);
        const unsigned state=mode>=4?X5_INTERRUPTED:X5_RESERVED;
        assert(fw.state()==state && fw.smu()==ack);
        assert(!d.setPowerState(0,&dev) && !d.setPowerState(1,&dev));
        assert(d.props.at("phx-x5-start-interrupted") && d.props.at("phx-x5-drain-failed"));
        assert(!d.x5Queues.epoch() && !*d.hangCall && d.isSleeping && d.vmFaulted);
        assert(!sim.fenceReads && fw.state()==state && fw.smu()==ack);
        d.stop(&dev);d.free();dev.balanced();sim={};
    }
}
static void wake_samples(){
    for(unsigned n=0;n<18;n++){
        IOPCIDevice dev;PhxBringup d;assert(d.start(&dev));
        assert(!d.setPowerState(0,&dev) && !*d.hangCall);
        unsigned base=sim.reads;
        if(n<12){sim.loss=n%6+1;sim.loseOnRead=base+(n<6?5:10);}
        else if(n<17)sim.badRead=base+6+n-12;
        else sim.flushMoveAt=base+6;
        assert(!d.setPowerState(1,&dev));
        assert(!*d.hangCall && !d.x5Queues.current(2) && d.isSleeping);
        assert(d.props.at("phx-x5-wake-held") && !d.props.at("phx-x5-online"));
        assert(!d.vmFaulted && d.hdpFlushDword==0x400);
        if(n<12)assert(sim.reads-base==(n<6?5u:10u));
        sim.loss=sim.loseOnRead=sim.flushMoveAt=sim.badRead=0;
        assert(!d.setPowerState(1,&dev));
        assert(!d.isSleeping && !d.x5Queues.bits() && d.x5Queues.current(2));
        assert(d.hdpFlushDword==(n==17?0x800u:0x400u) && *d.hangCall);
        d.stop(&dev);d.free();dev.balanced();sim={};
    }
}
static void mapping_loss(){
    for(unsigned loss=1;loss<=6;loss++)for(unsigned during=0;during<2;during++){
        IOPCIDevice dev;PhxBringup d;assert(d.start(&dev));
        assert(d.x5Queues.accept(0));
        d.gq[0].ready=true;d.gSeq=d.gq[0].fence=d.x5Last[0]=1;
        sim.loss=loss;
        if(during)sim.readyAt=1;
        else sim.fenceDelay=1;
        assert(!d.setPowerState(0,&dev));
        assert(d.vmFaulted && d.props.at("phx-x5-drain-unmapped") && !d.props.at("phx-x5-drain-timeout"));
        assert(sim.fenceReads==1 && d.gq[0].ready && d.x5Queues.epoch()==0);
        sim.loss=0;
        assert(!d.setPowerState(1,&dev) && d.isSleeping && !*d.hangCall);
        d.stop(&dev);d.free();dev.balanced();sim={};
    }
}
static void inter_engine(){
    for(unsigned n=0;n<11;n++){
        IOPCIDevice dev;PhxBringup d;
        assert(d.start(&dev) && d.x5Queues.accept(0) && d.x5Queues.accept(1));
        d.gSeq=2;
        for(unsigned q=0;q<2;q++){
            d.gq[q].ready=true;
            d.gq[q].fence=d.x5Last[q]=q+1;
        }
        if(n<6){sim.loss=n+1;sim.fenceDelay=1;}
        if(n==6)sim.fenceDelay=20000000;
        if(n==7)sim.fenceDelay=10000000;
        if(n==8)sim.fenceDelay=9999999;
        if(n==9)d.fbAperPhys+=4096;
        if(n==10)sim.fenceDelay=21000000;
        assert(!d.setPowerState(0,&dev));
        const bool ok=n==8;
        assert(sim.fenceReads==(n==9?0u:(n==7 || ok)?2u:1u));
        assert(d.props.at("phx-x5-drain-unmapped")==unsigned(n<6 || n==9));
        assert(d.props.at("phx-x5-drain-timeout")==unsigned(n==6 || n==7 || n==10));
        assert(d.props.at("phx-x5-drain-pending")==unsigned(ok || n==9?0:n==7?2:3));
        assert(d.vmFaulted!=ok && d.gq[0].ready!=ok && d.gq[1].ready!=ok);
        sim.loss=0;
        assert(!d.setPowerState(1,&dev) && d.isSleeping!=ok);
        d.stop(&dev);d.free();dev.balanced();sim={};
    }
    puts("Eleven dual-engine suspend faults and boundaries checked");
}
static void deadlines(){
    for(unsigned n=0;n<5;n++){
        IOPCIDevice dev;PhxBringup d;
        assert(d.start(&dev) && d.x5Queues.accept(0));
        d.gq[0].ready=true;d.gSeq=d.gq[0].fence=d.x5Last[0]=3;
        if(n==0)sim.readyAt=19000000;
        if(n==1)sim.readyAt=20000000;
        if(n==2){sim.readyAt=1;sim.pauseExtra=99000000;}
        if(n==3)sim.fenceDelay=20000000;
        if(n==4)sim.fenceDelay=19999999;
        assert(!d.setPowerState(0,&dev));
        const bool timeout=n!=0 && n!=4;
        assert(d.props.at("phx-x5-drain-timeout")==timeout);
        assert(d.vmFaulted==timeout && d.x5Queues.epoch()==(timeout?0:2));
        assert(sim.fenceReads==(n<=1?20u:1u));
        if(n==1 || n==2)assert(d.props.at("phx-x5-drain-pending")==1);
        d.stop(&dev);d.free();dev.balanced();sim={};
    }
}
static void deferred(){
    IOPCIDevice dev;
    PhxBringup d;assert(d.start(&dev));watchedGpu=d.gpuLock;
    d.reapClients();assert(!d.reaps);
    IOAccelPhxNativeClient a,b;
    a.lastSeq=7;b.lastSeq=10;b.canFree=true;
    d.deferClient(&a);d.deferClient(&b);
    for(unsigned bits=1;bits<8;bits++){
        d.isSleeping=bits&1;d.vmFaulted=bits&2;d.stopped=bits&4;
        d.gSeq=20;
        d.reapClients();
        assert(!d.reaps && !a.attempts && !b.attempts && a.refs==2 && b.refs==2);
    }
    d.isSleeping=d.vmFaulted=d.stopped=false;
    d.gSeq=6;d.reapClients();
    assert(!a.attempts && !b.attempts);
    d.gSeq=7;d.reapClients();
    assert(a.attempts==1 && a.refs==2 && b.refs==2);
    d.gSeq=10;d.reapClients();
    assert(a.attempts==2 && a.refs==2 && b.attempts==1 && b.refs==1);
    a.canFree=true;d.reapClients();
    assert(a.attempts==3 && a.refs==1 && !d.retiringClients && d.reaps==4);
    d.reapClients();assert(d.reaps==4);
    d.stop(&dev);d.free();watchedGpu=nullptr;dev.balanced();sim={};
}
static void tick_case(){
    IOPCIDevice dev;
    PhxBringup d;
    assert(d.start(&dev));
    watchedGpu=d.gpuLock;
    assert(*d.hangCall);
    *d.hangCall=false;
    d.hangTick(&d,nullptr);
    assert(*d.hangCall && sim.events==2 && d.checks==1);
    assert(!d.setPowerState(0,&dev) && !*d.hangCall && sim.cancels==1 && sim.waits==1);
    d.hangTick(&d,nullptr);
    d.x5ArmTick();
    assert(!*d.hangCall && d.checks==1);
    assert(!d.setPowerState(1,&dev) && *d.hangCall);
    *d.hangCall=false;
    d.parkDuringCheck=true;
    d.hangTick(&d,nullptr);
    assert(!*d.hangCall && d.checks==2 && sim.events==3);
    d.isSleeping=false;d.parkDuringCheck=false;
    d.x5ArmTick();
    d.stop(&dev);
    assert(sim.cancels==2 && sim.waits==2 && !d.hangCall);
    d.hangTick(&d,nullptr);
    assert(d.checks==2 && sim.events==4);
    d.free();watchedGpu=nullptr;dev.balanced();assert(!sim.live);
    sim={};
}
int main(){
    early_firmware();
    puts("Eleven boot interruptions before PSP ring allocation held");
    wake_samples();
    // Every internal boundary between layout and HDP reads, both passes.
    for(unsigned after:{1u,2u,3u,4u,6u,7u,8u,9u})for(unsigned loss=1;loss<=6;loss++){
        IOPCIDevice dev;PhxBringup d;assert(d.start(&dev));
        assert(!d.setPowerState(0,&dev));
        sim.loseOnRead=sim.reads+after;sim.loss=loss;
        assert(!d.setPowerState(1,&dev) && sim.reads==sim.loseOnRead);
        assert(d.isSleeping && !*d.hangCall && d.props.at("phx-x5-wake-held"));
        sim.loseOnRead=sim.loss=0;
        assert(!d.setPowerState(1,&dev) && !d.isSleeping && *d.hangCall);
        d.stop(&dev);d.free();dev.balanced();sim={};
    }
    puts("48 wake interruptions stopped before the next register and retried cleanly");
    puts("Eighteen unstable wake snapshots held, then stable retries allowed");
    mapping_loss();
    puts("Twelve losses of the PCI window stopped drain and preserved queues");
    inter_engine();
    deadlines();
    puts("Five suspend deadlines, no final poll after expiration");
    deferred();
    puts("Seven closed retirement states, ordered release and retry");
    tick_case();
    puts("Watchdog arm serialized with sleep and stop, two final waits");
    for(unsigned mode=0;mode<22;++mode)sleep_case(mode);
    puts("22 PM transitions including both engine timeouts, retry and held wake");
    pin_test(false);pin_test(true);
    control_test();
    puts("PSP and page table holds retained across stop");
    IOPCIDevice d;
    attempt(d,true);d.cmd=6;attempt(d,true);
    IOService other;
    attempt(d,false,&other);
    sim.off=true;attempt(d);
    sim.badParent=true;attempt(d);
    sim.inactive=true;attempt(d);
    for(auto *field:{&d.vendor,&d.device,&d.sv,&d.sd}){
        *field^=1;attempt(d);*field^=1;
    }
    d.rev^=1;attempt(d);d.rev^=1;
    for(uint16_t cmd:{0,1,4,5,65535}){d.cmd=cmd;attempt(d);}
    d.cmd=2;
    for(int i=0;i<3;i++){
        sim.badLock=i+1;attempt(d);
        sim.badMap=i;attempt(d);
        sim.badResource=i;attempt(d);
        sim.badVirtual=i;
        const IOMemoryMap keep=d.maps[i];
        attempt(d);d.maps[i]=keep;
        d.maps[i].va++;attempt(d);d.maps[i]=keep;
        d.resources[i].base+=4096;attempt(d);d.resources[i]=keep;
        d.resources[i].length-=4096;attempt(d);d.resources[i]=keep;
        d.maps[i].base=d.resources[i].base=d.maps[(i+1)%3].base;
        attempt(d);d.maps[i]=d.resources[i]=keep;
        d.maps[i].length=d.resources[i].length=0;
        attempt(d);d.maps[i]=d.resources[i]=keep;
    }
    // Include the initial HDP sample before enabling bus mastering.
    for(unsigned i=1;i<=11;i++){sim.badRead=i;attempt(d);}
    for(unsigned i=15;i<=16;i++){sim.badRead=i;attempt(d,false,nullptr,2);}
    sim.flushMoveAt=11;attempt(d);
    sim.flushMoveAt=15;attempt(d,false,nullptr,2);
    sim.flushMoveAt=16;attempt(d,false,nullptr,2);
    // Each boundary must stop the next MMIO sample. A pre-enabled device
    // must never be disabled by this driver, even when it vanishes.
    d.cmd=6;
    for(unsigned after=1;after<=16;after++)for(unsigned loss=1;loss<=6;loss++){
        sim.loseOnRead=after;sim.loss=loss;
        attempt(d);
    }
    d.cmd=2;
    for(unsigned after=12;after<=16;after++)for(unsigned loss=4;loss<=6;loss++){
        sim.loseOnRead=after;sim.loss=loss;
        attempt(d,false,nullptr,2);
    }
    puts("111 cold PCI window losses and 3 unstable HDP samples rejected");
    sim.noTimer=true;attempt(d);
    sim.blackout=true;attempt(d,false,nullptr,1);
    for(unsigned i=12;i<=14;i++){sim.badRead=i;attempt(d,false,nullptr,2);}
    sim.badPm=true;attempt(d,false,nullptr,2);
    d.cmd=6;sim.badPm=true;attempt(d);
    d.cmd=2;
    printf("%u PCI service starts, %u rejected, balanced mappings and locks, hardware writes 0\n",accepted,rejected);
}
