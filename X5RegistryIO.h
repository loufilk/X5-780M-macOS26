// SPDX-License-Identifier: MIT
#pragma once
#include "X5Registry.h"
#include <string.h>
#ifndef X5_REGISTRY_FIXTURE
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#endif

// No PCI configuration reads, service opens or user-client selectors.
typedef struct {
    uint64_t service,parent,epoch,startup,boot,mes,command,flush,cu,rb;
    X5Layout layout;
    int online,ready,held,debug;
    unsigned phase;
} X5Status;

static inline int x5_number(io_service_t service,CFStringRef key,uint64_t *out){
    CFTypeRef raw=IORegistryEntryCreateCFProperty(service,key,kCFAllocatorDefault,0);
    if(!raw)return 0;
    int64_t value=0;
    int ok=CFGetTypeID(raw)==CFNumberGetTypeID() && !CFNumberIsFloatType((CFNumberRef)raw) &&
        CFNumberGetValue((CFNumberRef)raw,kCFNumberSInt64Type,&value) && value>=0;
    CFRelease(raw);
    if(ok)*out=(uint64_t)value;
    return ok;
}
static inline int x5_boolean(io_service_t service,CFStringRef key,int *out){
    CFTypeRef raw=IORegistryEntryCreateCFProperty(service,key,kCFAllocatorDefault,0);
    if(!raw)return 0;
    int ok=CFGetTypeID(raw)==CFBooleanGetTypeID();
    if(ok)*out=!!CFBooleanGetValue((CFBooleanRef)raw);
    CFRelease(raw);
    return ok;
}
static inline int x5_pci_field(io_service_t parent,CFStringRef key,uint32_t expected){
    CFTypeRef raw=IORegistryEntryCreateCFProperty(parent,key,kCFAllocatorDefault,0);
    if(!raw)return 0;
    int ok=CFGetTypeID(raw)==CFDataGetTypeID() && CFDataGetLength((CFDataRef)raw)==4;
    if(ok){
        const uint8_t *v=CFDataGetBytePtr((CFDataRef)raw);
        ok=v && (v[0]|(uint32_t)v[1]<<8|(uint32_t)v[2]<<16|(uint32_t)v[3]<<24)==expected;
    }
    CFRelease(raw);
    return ok;
}
static inline int x5_board(io_service_t pci,uint64_t *id){
    return pci && IOObjectConformsTo(pci,"IOPCIDevice") &&
        x5_pci_field(pci,CFSTR("vendor-id"),0x1002) &&
        x5_pci_field(pci,CFSTR("device-id"),0x1900) &&
        x5_pci_field(pci,CFSTR("revision-id"),0xba) &&
        x5_pci_field(pci,CFSTR("subsystem-vendor-id"),0x1d05) &&
        x5_pci_field(pci,CFSTR("subsystem-id"),0x5008) &&
        !IORegistryEntryGetRegistryEntryID(pci,id) && *id;
}
static inline int x5_registry_read(io_service_t s,X5Status *out){
    X5Status a;
    memset(&a,0,sizeof a);
    if(!s || !out || !IOObjectConformsTo(s,"PhxBringup") ||
       IORegistryEntryGetRegistryEntryID(s,&a.service) || !a.service)return 0;
    io_registry_entry_t pci=0;
    if(IORegistryEntryGetParentEntry(s,kIOServicePlane,&pci) || !pci)return 0;
    int same=x5_board(pci,&a.parent);
    IOObjectRelease(pci);
    uint64_t registry=0,build=0,layout=0,plan=0;
    int assumed=1;
    if(!same || a.parent==a.service ||
       !x5_number(s,CFSTR("phx-x5-registry"),&registry) || registry!=X5_REGISTRY_V1 ||
       !x5_number(s,CFSTR("phx-build"),&build) || build!=34 ||
       !x5_number(s,CFSTR("phx-x5-layout"),&layout) || layout!=X5_LAYOUT_V1 ||
       !x5_number(s,CFSTR("phx-x5-plan"),&plan) || plan!=X5_PLAN_VERSION ||
       !x5_number(s,CFSTR("phx-x5-wake-epoch"),&a.epoch) ||
       !x5_number(s,CFSTR("phx-x5-startup"),&a.startup) || a.startup>2 ||
       !x5_number(s,CFSTR("phx-x5-boot-state"),&a.boot) || a.boot>X5_INTERRUPTED ||
       !x5_number(s,CFSTR("phx-x5-mes-state"),&a.mes) || a.mes>X5_INTERRUPTED ||
       !x5_number(s,CFSTR("phx-pci-cmd-after"),&a.command) || a.command>=UINT16_MAX || (a.command&6)!=6 ||
       !x5_number(s,CFSTR("phx-hdp-flush-dword"),&a.flush) || a.flush>UINT32_MAX/4 ||
       !x5_number(s,CFSTR("phx-fb-mc-base"),&a.layout.mc) ||
       !x5_number(s,CFSTR("phx-fb-phys"),&a.layout.phys) ||
       !x5_number(s,CFSTR("phx-fb-size"),&a.layout.size) ||
       !x5_number(s,CFSTR("phx-fb-aper-len"),&a.layout.window) || !x5_valid(a.layout) ||
       !x5_boolean(s,CFSTR("phx-x5-topology-assumed"),&assumed) || assumed ||
       !x5_boolean(s,CFSTR("phx-x5-online"),&a.online) ||
       !x5_boolean(s,CFSTR("phx-x5-wake-held"),&a.held) ||
       !x5_boolean(s,CFSTR("phx-debug"),&a.debug) ||
       !x5_boolean(s,CFSTR("phx-x5-queues-ready"),&a.ready))return 0;
    if(a.ready && (!x5_number(s,CFSTR("phx-topology-cu"),&a.cu) || a.cu!=12 ||
       !x5_number(s,CFSTR("phx-topology-rb-mask"),&a.rb) || !a.rb || a.rb>15))return 0;
    a.phase=x5_checkpoint(a.startup,a.boot,a.mes,a.online && !a.held && a.epoch,a.ready);
    *out=a;
    return 1;
}
static inline int x5_equal_status(const X5Status *a,const X5Status *b){
    return a->service==b->service && a->parent==b->parent && a->epoch==b->epoch &&
        a->startup==b->startup && a->boot==b->boot && a->mes==b->mes && a->command==b->command &&
        a->flush==b->flush && a->cu==b->cu && a->rb==b->rb && x5_same(a->layout,b->layout) &&
        a->online==b->online && a->ready==b->ready && a->held==b->held && a->debug==b->debug &&
        a->phase==b->phase;
}
static inline int x5_registry_stable(io_service_t s,X5Status *out){
    X5Status a,b;
    if(!out || !x5_registry_read(s,&a) || !x5_registry_read(s,&b) || !x5_equal_status(&a,&b))return 0;
    *out=b;
    return 1;
}
