// SPDX-License-Identifier: MIT
#include "registry_fixture.h"
#include <cstdio>
#include <initializer_list>
using io_service_t=unsigned;
using io_object_t=unsigned;
static unsigned cursor[20],refs[20],inventoryCase;
static const unsigned kIOMainPortDefault=0;
static const char *IOServiceMatching(const char *name){return name;}
static int IOServiceGetMatchingServices(unsigned port,const char *name,unsigned *iter){
    assert(port==0 && name);
    const bool pci=!strcmp(name,"IOPCIDevice");
    assert(pci || !strcmp(name,"PhxBringup"));
    *iter=pci?10:11;
    ++refs[*iter];cursor[*iter]=0;return 0;
}
static unsigned IOIteratorNext(unsigned it){
    assert(it==10 || it==11);
    const unsigned n=cursor[it]++;
    unsigned result=0;
    if(it==10){
        if(!n)result=6;
        if(n==1 && inventoryCase!=1)result=4;
        if(n==2 && inventoryCase==2)result=5;
    }else{
        if(!n && inventoryCase!=3)result=1;
        if(n==1 && inventoryCase==4)result=2;
    }
    if(result)++refs[result];
    return result;
}
static int IOIteratorIsValid(unsigned it){
    return !((it==10 && inventoryCase==5) || (it==11 && inventoryCase==6));
}
static void IOObjectRelease(unsigned obj){
    if(parentLive){assert(obj==4 || obj==5);--parentLive;return;}
    assert(obj && obj<20 && refs[obj]);--refs[obj];
}
#define main x5_registry_entry
#include "X5Preflight.cpp"
#undef main

using io_connect_t=unsigned;
using io_iterator_t=unsigned;
enum {IO_OBJECT_NULL=0,PHXN_UC_TYPE=0x4e34384e,KERN_SUCCESS=0,kIOReturnNotOpen=1,kIOReturnNotReady=2};
static unsigned opens,closes,afterOpen;
static unsigned mach_task_self(){return 7;}
static int IOServiceOpen(unsigned s,unsigned task,unsigned type,unsigned *p){
    assert(s==1 && task==7 && type==PHXN_UC_TYPE && !*p);
    if(afterOpen==1)return -1;
    ++opens;*p=19;
    if(afterOpen==2)regStage=2;
    if(afterOpen==3)regFault=11;
    if(afterOpen==4)ordinal=reads+10,mutation=3;
    return 0;
}
static unsigned closeCase;
static int IOServiceClose(unsigned p){
    assert(p==19 && opens>closes);++closes;
    if(closeCase==2)regStage=0;
    if(closeCase==3)regFault=11;
    if(closeCase>=4)inventoryCase=closeCase==4?3:closeCase==5?4:6;
    return closeCase==1?-1:0;
}
static int IOConnectCallMethod(unsigned port,unsigned op,const uint64_t *,unsigned,const uint8_t *,unsigned,
                               uint64_t *out,uint32_t *n,void *,void *){
    assert(port==19 && op==X5_SEL_LAYOUT && *n==4);
    out[0]=0x800000000ull;out[1]=0x200000000ull;out[2]=out[3]=256<<20;
    if(afterOpen==5)out[1]+=16<<20;
    return 0;
}
#include "Device.hpp"
static void clean(){
    for(unsigned n:refs)assert(!n);
    assert(!propLive && !parentLive);
    assert(opens==closes);
    ordinal=mutation=regFault=reads=inventoryCase=afterOpen=0;
}
int main(){
    for(unsigned i=0;i<8;i++){
        regStage=1;afterOpen=i;
        {
            x5client::Device d;
            bool ok=d.connect(i==6?X5_QUEUES:X5_COLD,true);
            assert(ok==(i==0 || i==5 || i==7));
            if(ok){
                uint32_t n=4;uint64_t out[4];
                assert(d.stable(0) && !d.connect());
                assert(d.call(X5_SEL_LAYOUT,nullptr,0,nullptr,0,out,n)==(i==5?kIOReturnNotReady:0));
                regStage=2;assert(d.phase(X5_FIRMWARE) && !d.stable(0));
            }
        }
        clean();
    }
    assert(opens==6 && closes==6);
    for(unsigned phase=1;phase<=3;phase++)for(closeCase=0;closeCase<=6;closeCase++){
        regStage=phase==2?1:phase;
        {
            x5client::Device d;
            assert(d.connect(regStage,true));
            regStage=phase;
            assert(d.finish(phase)==!closeCase);
            assert(!d.port && !d.finish(phase) && !d.connect());
            uint32_t n=0;
            assert(d.call(X5_SEL_LAYOUT,nullptr,0,nullptr,0,nullptr,n)==kIOReturnNotOpen);
        }
        clean();
    }
    closeCase=0;
    assert(opens==27 && closes==27);
    puts("21 single close and provider rediscovery cases passed");
    puts("Eight connection, identity and live layout cases");
    for(unsigned i=0;i<=14;++i){
        regStage=1;
        {
            x5client::Device d;
            assert(d.connect(X5_COLD,true));
            regStage=i==1?1:4;
            if(i==2)++d.epoch;
            if(i>=3 && i<=14){
                ordinal=reads+(i<=8?25:26);
                mutation=(i-3)%6+1;
            }
            assert(d.rejection(2)==(i?0u:0xffff0006u));
            if(!i)assert(!d.rejection(1) && !d.rejection(3) && !d.rejection(0));
        }
        clean();
    }
    puts("15 typed PSP status checks passed");
    for(unsigned i=0;i<=14;++i){
        regStage=1;
        {
            x5client::Device d;
            assert(d.connect(X5_COLD,true));
            regStage=i==1?1:4;
            if(i==2)++d.epoch;
            if(i>=3){ordinal=reads+(i<=8?25:26);mutation=(i-3)%6+1;}
            uint32_t size=77;
            assert(d.tmrMismatch(size)==(i==0));
            assert(size==(i?77u:0x02000000u));
        }
        clean();
    }
    puts("15 typed TMR size checks passed");
    unsigned failures=0;
    X5Status a{};
    for(regStage=0;regStage<=3;regStage++){
        assert(x5_registry_stable(1,&a) && a.phase==regStage);
        assert(reads==(regStage==3?52u:48u));clean();
        const char *args[]={"X5Preflight","--registry"};
        assert(x5_registry_entry(2,args)==(regStage?0:5));clean();
    }
    regStage=3;
    for(unsigned index=1;index<=52;index++){
        const unsigned k=(index-1)%26+1;
        for(unsigned f=1;f<=6;f++){
            if(k>=20 && k<=24 && f>3)continue;
            ordinal=index;mutation=f;
            X5Status out{};out.service=87;
            assert(!x5_registry_stable(1,&out) && out.service==87);
            ++failures;clean();
        }
    }
    for(unsigned i=1;i<=10;i++){
        regFault=i;assert(!x5_registry_stable(1,&a));++failures;clean();
    }
    for(unsigned i=1;i<=6;i++){
        inventoryCase=i;assert(inventory()==(i>=5?3:4));++failures;clean();
    }
    regFault=11;assert(inventory()==4);++failures;clean();
    printf("Registry reader rejected %u corrupt or ambiguous states, no live references\n",failures);
}
