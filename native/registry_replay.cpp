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

static void clean(){
    for(unsigned n:refs)assert(!n);
    assert(!propLive && !parentLive);
    ordinal=mutation=regFault=reads=inventoryCase=0;
}
int main(){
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
