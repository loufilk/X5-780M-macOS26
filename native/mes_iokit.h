// SPDX-License-Identifier: MIT
#pragma once
#include <unistd.h>
#include <stdint.h>
#include <stddef.h>
#include <assert.h>
#define usleep(n) ((void)(n))
typedef unsigned io_service_t,io_connect_t;
typedef int kern_return_t;
#define kIOMainPortDefault 0
#define mach_task_self() 1
#define IOServiceMatching(s) (s)
#define IOServiceGetMatchingService(port,what) 1
static inline int IOServiceOpen(unsigned s,unsigned task,unsigned type,unsigned *conn){
    assert(s==1 && task==1 && type==0x4e34384e);*conn=1;return 0;
}
static inline void IOObjectRelease(unsigned service){assert(service==1);}
void IOServiceClose(io_connect_t);
int IOConnectCallScalarMethod(io_connect_t,unsigned,const uint64_t *,unsigned,uint64_t *,unsigned *);
int IOConnectCallMethod(io_connect_t,unsigned,const uint64_t *,unsigned,const void *,size_t,
                        uint64_t *,unsigned *,void *,size_t *);
