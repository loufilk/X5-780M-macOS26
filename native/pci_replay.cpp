// SPDX-License-Identifier: MIT
#include "pci_service.hpp"
struct PhxBringup:IOService {
    IOPCIDevice *pci{};
    IOMemoryMap *mmio{},*fbAper{},*doorbellMap{};
    IORWLock *lifecycleLock{};
    IOLock *gpuLock{},*smuLock{};
    uint64_t fbAperLen{},fbAperPhys{},fbMcBase{},fbPhys{},fbSize{};
    bool debug{},x5VideoAllowed{},isSleeping{},stopped{},hangStop{},x5DmaSeen{};
    uint32_t hdpFlushDword{};
    x5::Queues x5Queues;
    thread_call_t hangCall{};
    IOBufferMemoryDescriptor *sysBuf{};
    struct VmCtx {IOBufferMemoryDescriptor *chunk[2]{};unsigned hw{};} vm[2]{};
    struct HwVmid {unsigned ctx{},binding{};uint64_t lastSeq{},lastUse{};} hwv[2]{};
    struct Queue {bool ready;uint64_t fence;} gq[2]{};
    static void hangTick(void *,void *){assert(false);}
    bool isStopped() const{return stopped;}
    void clearRing(){setProperty("phx-x5-startup",0ull,32);}
    uint32_t rreg(uint32_t k)const{
        assert(mmio && fbAper && doorbellMap && pci && !pci->isInactive() && (pci->cmd&2));
        assert((k+1ull)*4<=mmio->getLength());
        if(++sim.reads==sim.badRead)return UINT32_MAX;
        switch(k){
        case PHX_MMMC_VM_FB_LOCATION_BASE:return 0x800;
        case PHX_MMMC_VM_FB_LOCATION_TOP:return 0x80f;
        case PHX_MMMC_VM_FB_OFFSET:return 0x200;
        case PHX_NBIO_REMAP_HDP_MEM_FLUSH_CNTL:return 0x1000;
        default:assert(false);return UINT32_MAX;
        }
    }
    #include "Windows.inc"
    bool start(IOService *);
    void stop(IOService *);
    void free();
    void readFbLayout();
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
        assert(dev.cmd==before && !dev.props.count("model") && !dev.props.count("VRAM,totalMB"));
        ++rejected;
    }
    driver.free();dev.balanced();
    assert(!sim.live && !sim.pm);
    sim={};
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
int main(){
    pin_test(false);pin_test(true);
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
    // All three snapshots must agree before changing the PCI command word.
    for(unsigned i=1;i<=9;i++){sim.badRead=i;attempt(d);}
    sim.noTimer=true;attempt(d);
    sim.blackout=true;attempt(d,false,nullptr,1);
    for(unsigned i=10;i<=12;i++){sim.badRead=i;attempt(d,false,nullptr,2);}
    sim.badPm=true;attempt(d,false,nullptr,2);
    d.cmd=6;sim.badPm=true;attempt(d);
    d.cmd=2;
    printf("%u PCI service starts, %u rejected, balanced mappings and locks, hardware writes 0\n",accepted,rejected);
}
