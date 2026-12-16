// SPDX-License-Identifier: MIT
#pragma once
#include "X5Resume.hpp"
#include "X5Layout.h"
namespace x5 {
// Apertures returned by IOPCIDevice, not values decoded from raw BARs.
struct PciWindows { Aperture fb,bells,regs; };
constexpr uint64_t lastDoorbell=0x458u+8u;
constexpr uint64_t layoutBytes=(0x1a8edull+1)*4;
inline bool pciCommand(uint16_t cmd,bool dma){
    const unsigned mask=dma?6:2;
    return cmd!=UINT16_MAX && (cmd&mask)==mask;
}
inline bool aperture(Aperture a,uint64_t minimum){
    return a.base && a.length>=minimum && !((a.base|a.length)&4095) &&
           a.base<=UINT64_MAX-a.length;
}
inline bool separate(Aperture a,Aperture b){
    return a.base<b.base?b.base-a.base>=a.length:a.base-b.base>=b.length;
}
inline bool windows(PciWindows p){
    return aperture(p.fb,X5_TMR_OFF+X5_TMR_LEN) && aperture(p.bells,lastDoorbell) &&
           aperture(p.regs,layoutBytes) && separate(p.fb,p.bells) &&
           separate(p.bells,p.regs) && separate(p.fb,p.regs);
}
inline uint32_t flushDword(uint32_t offset,uint64_t length){
    return offset && !(offset&3) && (uint64_t)offset+4<=length ? offset/4 : 0;
}
}
