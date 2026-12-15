#pragma once
#include <stdint.h>
namespace x5 {
struct Ports { uint32_t op, rt, count; };
inline bool controller(uint16_t vendor, uint16_t dev, uint16_t subVendor, uint16_t subDevice) {
    return vendor==0x1022 && subVendor==0x1d05 && subDevice==0x5008 &&
        (dev==0x15b9 || dev==0x15ba || dev==0x15c0 || dev==0x15c1);
}
inline unsigned usbBit(uint16_t id){
    switch(id){
        case 0x15b9:return 1;
        case 0x15ba:return 2;
        case 0x15c0:return 4;
        case 0x15c1:return 8;
        default:return 0;
    }
}
struct Controllers {
    unsigned mask=0;
    bool duplicate=false;
    void add(uint16_t id){
        const auto bit=usbBit(id);
        duplicate|=!bit || (mask&bit)!=0;
        mask|=bit;
    }
    bool complete()const{return mask==15 && !duplicate;}
};
// Keep the four-controller route coherent. Always attempt every rollback.
template<class Switch>
inline unsigned routeGroup(unsigned count,bool requested,Switch change){
    Controllers devices{};unsigned active=0;
    for(unsigned i=0;i<count;i++){
        uint16_t id=change(i,requested);
        if(id){devices.add(id);++active;}
    }
    if(requested && (count!=4 || active!=4 || !devices.complete())){
        for(unsigned i=count;i>0;i--)change(i-1,false);
        return 0;
    }
    return requested?active:0;
}
// HCSParams1.MaxIntrs and RTSOFF are untrusted after a power cycle.
inline bool ports(uint64_t length, uint32_t caps, uint32_t hcs, uint32_t rt, Ports &p) {
    uint32_t op=caps&255, count=(hcs>>8)&2047;
    if (caps==UINT32_MAX || hcs==UINT32_MAX || rt==UINT32_MAX || !length ||
        op<0x20 || (op&3) || !count || count>1024 || (rt&31) || rt<op+8) return false;
    uint64_t end=uint64_t(rt)+0x20+uint64_t(count)*32;
    if (end>length || end>UINT32_MAX) return false;
    p={op,rt,count>8?8u:count};
    return true;
}
inline bool validMsi(uint8_t off) { return off>=0x40 && off<=0xfc && !(off&3); }
struct Transition {
    bool selected=false, asleep=false;
    uint32_t delay=45000, nextScan=0;
    void boot(int arg) {
        selected=arg>0; asleep=false; nextScan=0;
        delay=arg>1 && arg<=300 ? uint32_t(arg)*1000 : 45000;
    }
    void pause() { asleep=true; }
    bool resume() {
        if (!asleep) return false;
        asleep=false; delay=3000; nextScan=0;
        return selected;
    }
    enum Job : unsigned { Scan=1, Poll=2, Switch=4 };
    struct Plan { unsigned work, nextMs; };
    Plan step(uint64_t ms, bool complete) {
        if (!selected || asleep) return {0,0};
        bool late=ms>=delay;
        if (late && complete) return {0,0};
        bool scan=ms>=nextScan;
        if (scan) nextScan=uint32_t(ms>315000?315000:ms)+500;
        unsigned work=(scan?unsigned(Scan):0u) | (late?unsigned(Switch):unsigned(Poll));
        return {work,late?(ms<delay+15000u?500u:0u):2u};
    }
};
// Read back both configuration bits. Preserve unrelated PCI command changes.
struct MsiRoute {
    uint16_t originalMask;
    enum Result { On, Off, Rejected, Failed };
    template<class Config> Result restore(Config &pci) {
        uint16_t command=pci.command(), msi=pci.msi();
        if (command==0xffff || msi==0xffff) return Failed;
        pci.command(command|0x400);
        pci.msi(msi|1);
        command=pci.command(); msi=pci.msi();
        if (command==0xffff || msi==0xffff || !(msi&1)) return Failed;
        if (!originalMask) pci.command(command&~0x400);
        command=pci.command();
        return command!=0xffff && (command&0x400)==originalMask ? Off : Failed;
    }
    template<class Config> Result enable(Config &pci) {
        uint16_t command=pci.command(), msi=pci.msi();
        if (command==0xffff || msi==0xffff || !(msi&1) || !(command&2)) return Rejected;
        originalMask=command&0x400;
        pci.msi(msi&~1);
        msi=pci.msi();
        if (msi==0xffff || msi&1) return restore(pci);
        pci.command(command&~0x400);
        command=pci.command();
        return command!=0xffff && !(command&0x400) ? On : restore(pci);
    }
};
// No S3 policy for the measured X5 firmware. XNU v2 sleep vars and parameters.
inline uint32_t sleepType(uint32_t sig, uint32_t version, uint32_t mode) {
    return sig==0x54504c53 && version==2 && mode==25 ? 4 : 1;
}
struct PowerEdge {
    bool off=false;
    enum Event { NoChange, Sleep, Wake };
    Event update(bool powered) {
        if (powered==!off) return NoChange;
        off=!powered;
        return powered?Wake:Sleep;
    }
};
}
