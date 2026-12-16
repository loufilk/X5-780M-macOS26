// SPDX-License-Identifier: MIT
#pragma once
#include <unistd.h>
#include <stdint.h>
#include <stddef.h>
#include <assert.h>
#define usleep(n) ((void)(n))
typedef unsigned io_service_t,io_connect_t,io_iterator_t;
typedef const char *CFMutableDictionaryRef;
typedef int kern_return_t;
#define kIOMainPortDefault 0
#define mach_task_self() 1
extern unsigned x5_lookup_case,x5_objects;
#define X5_MES_REGISTRY
uint64_t x5_test_clock(void);
#define X5_MES_NOW() x5_test_clock()
int64_t x5_mes_registry_value(const char *,int64_t);
unsigned x5_mes_registry_phase(void);
#include "registry_fixture.h"
static unsigned x5_cursor;
#define IOServiceMatching(s) (x5_lookup_case==37?NULL:(s))
static inline int IOServiceGetMatchingServices(unsigned port,const char *name,unsigned *it){
    assert(!port && name);
    if(x5_lookup_case==38)return -1;
    if(x5_lookup_case==39)return 0;
    regStage=x5_mes_registry_phase();
    regFault=x5_lookup_case==45?2:0;
    assert(!parentLive && !propLive);
    x5_objects|=8;x5_cursor=0;*it=3;return 0;
}
static inline unsigned IOIteratorNext(unsigned it){
    assert(it==3);
    if(x5_lookup_case==40 || (x5_cursor && x5_lookup_case!=41))return 0;
    x5_objects|=1u<<++x5_cursor;
    return x5_cursor;
}
static inline int IOIteratorIsValid(unsigned it){
    assert(it==3);
    return x5_lookup_case!=42;
}
static inline int IOServiceOpen(unsigned s,unsigned task,unsigned type,unsigned *conn){
    assert(s==1 && task==1 && type==0x4e34384e);if(x5_lookup_case==43)return -1;
    *conn=x5_lookup_case==44?0:1;return 0;
}
static inline void IOObjectRelease(unsigned service){
    if(service==4){assert(parentLive==1);--parentLive;return;}
    assert(service && service<=3 && (x5_objects&(1u<<service)));
    x5_objects&=~(1u<<service);
}
kern_return_t IOServiceClose(io_connect_t);
int IOConnectCallScalarMethod(io_connect_t,unsigned,const uint64_t *,unsigned,uint64_t *,unsigned *);
int IOConnectCallMethod(io_connect_t,unsigned,const uint64_t *,unsigned,const void *,size_t,
                        uint64_t *,unsigned *,void *,size_t *);
