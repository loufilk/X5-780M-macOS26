// SPDX-License-Identifier: MIT
// C-compatible CoreFoundation/IORegistry fixtures shared with the scheduler test.
#pragma once
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#define X5_REGISTRY_FIXTURE
#include "X5Registry.h"
typedef unsigned io_registry_entry_t;
typedef const char *CFStringRef;
#define CFSTR(k) k
#define kIOServicePlane "IOService"
#define kCFAllocatorDefault 0
enum { kCFNumberSInt64Type=1, kNumber=1, kData, kBoolean };
typedef struct {unsigned type;int64_t number;unsigned len;int fp,unreadable;} RegItem;
typedef const RegItem *CFTypeRef,*CFNumberRef,*CFBooleanRef,*CFDataRef;
static unsigned propLive,parentLive,reads,ordinal,mutation,regFault,regStage=1;
static RegItem currentValue;
static unsigned CFGetTypeID(CFTypeRef p){assert(propLive);return p->type;}
static unsigned CFNumberGetTypeID(void){return kNumber;}
static unsigned CFDataGetTypeID(void){return kData;}
static unsigned CFBooleanGetTypeID(void){return kBoolean;}
static int CFNumberIsFloatType(CFNumberRef p){assert(p->type==kNumber);return p->fp;}
static int CFNumberGetValue(CFNumberRef p,unsigned n,int64_t *out){
    assert(n==kCFNumberSInt64Type && p->type==kNumber);*out=p->number;return !p->unreadable;
}
static int CFBooleanGetValue(CFBooleanRef p){assert(p->type==kBoolean);return p->number!=0;}
static int CFDataGetLength(CFDataRef p){assert(p->type==kData);return (int)p->len;}
static const uint8_t *CFDataGetBytePtr(CFDataRef p){
    assert(p->type==kData);return p->unreadable?NULL:(const uint8_t *)&p->number;
}
static void CFRelease(CFTypeRef p){assert(p==&currentValue && propLive==1);--propLive;}
static int IOObjectConformsTo(unsigned i,const char *type){
    if(i==1)return regFault!=1 && !strcmp(type,"PhxBringup");
    return (i==4 || i==5 || i==6) && regFault!=2 && !strcmp(type,"IOPCIDevice");
}
static int IORegistryEntryGetRegistryEntryID(unsigned i,uint64_t *id){
    if((i==1 && regFault==3) || (i==4 && regFault==4))return -1;
    *id=(i==1 && regFault==5) || (i==4 && regFault==6)?0:1000+i;
    if(i==4 && regFault==7)*id=1001;
    if(i==1 && regFault==8 && reads>0)++*id;
    return 0;
}
static int IORegistryEntryGetParentEntry(unsigned i,const char *plane,unsigned *out){
    assert(i==1 && !strcmp(plane,kIOServicePlane) && !parentLive);
    if(regFault==9)return -1;
    if(regFault==10)return 0;
    *out=regFault==11?5:4;
    ++parentLive;return 0;
}
static CFTypeRef IORegistryEntryCreateCFProperty(unsigned entry,CFStringRef key,int alloc,int options){
    assert(!alloc && !options && !propLive);
    const int fw=regStage==2 || regStage==3,ready=regStage==3;
    const struct {const char *key;unsigned type;int64_t value;} fields[]={
        {"vendor-id",kData,0x1002},{"device-id",kData,0x1900},{"revision-id",kData,0xba},
        {"subsystem-vendor-id",kData,0x1d05},{"subsystem-id",kData,0x5008},
        {"phx-x5-registry",kNumber,X5_REGISTRY_V1},{"phx-build",kNumber,34},
        {"phx-x5-layout",kNumber,X5_LAYOUT_V1},{"phx-x5-plan",kNumber,X5_PLAN_VERSION},
        {"phx-x5-wake-epoch",kNumber,1},{"phx-x5-startup",kNumber,fw?2:regStage==4?1:0},
        {"phx-x5-boot-state",kNumber,fw?2:regStage==4?1:0},{"phx-x5-mes-state",kNumber,ready?2:0},
        {"phx-pci-cmd-after",kNumber,6},{"phx-hdp-flush-dword",kNumber,1024},
        {"phx-fb-mc-base",kNumber,0x800000000ll},{"phx-fb-phys",kNumber,0x200000000ll},
        {"phx-fb-size",kNumber,256<<20},{"phx-fb-aper-len",kNumber,256<<20},
        {"phx-x5-topology-assumed",kBoolean,0},{"phx-x5-online",kBoolean,regStage!=0},
        {"phx-x5-wake-held",kBoolean,0},{"phx-debug",kBoolean,1},{"phx-x5-queues-ready",kBoolean,ready},
        {"phx-x5-tmr-stop",kNumber,INT64_C(0x102000000)},
        {"phx-x5-psp-stop",kNumber,INT64_C(0x102ffff0006)},
        {"phx-topology-cu",kNumber,12},{"phx-topology-rb-mask",kNumber,13}
    };
    for(unsigned i=0;i<sizeof fields/sizeof *fields;i++){
        if(strcmp(key,fields[i].key))continue;
        assert((entry==1)==(fields[i].type!=kData));
        currentValue.type=fields[i].type;
        currentValue.number=fields[i].value;
        currentValue.len=4;currentValue.fp=currentValue.unreadable=0;
#ifdef X5_MES_REGISTRY
        currentValue.number=x5_mes_registry_value(key,currentValue.number);
#endif
        if(entry==6 && !strcmp(key,"device-id"))currentValue.number=0x15bf;
        if(++reads==ordinal){
            switch(mutation){
            case 1:return NULL;
            case 2:currentValue.type=9;break;
            case 3:currentValue.number^=1;break;
            case 4:currentValue.len=2;currentValue.fp=1;break;
            case 5:currentValue.unreadable=1;break;
            case 6:currentValue.number=-1;break;
            default:assert(false);
            }
        }
        ++propLive;return &currentValue;
    }
    assert(false);return NULL;
}
