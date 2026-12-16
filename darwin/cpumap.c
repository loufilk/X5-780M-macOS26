// SPDX-License-Identifier: MIT
// Exercise Mesa's actual mapping cache with a transport substituted for IOKit.
#include "ac_darwin_kext.h"
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
struct core { pthread_mutex_t bo_lock; struct acd_kext *kext; };
typedef struct device { bool host_bo; struct core *core; } *acd_device_handle;
typedef struct buffer { uint32_t handle, cpu_refs; size_t cpu_size; uint64_t size; void *cpu; } *amdgpu_bo_handle;
static size_t span=4096;
static unsigned opened,closed;
static char memory[16384];
int acd_kext_bo_map(struct acd_kext *k,uint32_t handle,void **addr,size_t *n) {
   assert(handle==3);
   opened++;
   *n=span;*addr=memory;return 0;
}
int acd_kext_bo_unmap(struct acd_kext *k,uint32_t handle,void *addr) {
   assert(handle==3 && addr==memory);
   closed++;return 0;
}
#include "cpumap.inc"
int main(void) {
   struct core c={.bo_lock=PTHREAD_MUTEX_INITIALIZER};
   struct device dev={.core=&c};
   struct buffer bo={.handle=3,.size=8192};
   void *p=&bo;
   for(span=4096;span<=16384;span*=4){
      assert(acd_bo_cpu_map(&dev,&bo,&p)==-EIO);
      assert(!bo.cpu && !bo.cpu_size && !bo.cpu_refs && p==&bo && opened==closed);
   }
   span=8192;
   for(int i=1;i<=64;i++) {
      assert(!acd_bo_cpu_map(&dev,&bo,&p));
      assert(p==memory && bo.cpu_refs==(unsigned)i && opened==3 && closed==2);
   }
   for(int i=0;i<65;i++) assert(!acd_bo_cpu_unmap(&dev,&bo));
   assert(!bo.cpu_refs && opened==3 && closed==2 && bo.cpu==memory);
   bo.cpu_refs=UINT32_MAX;p=NULL;
   assert(acd_bo_cpu_map(&dev,&bo,&p)==-EOVERFLOW && !p && bo.cpu_refs==UINT32_MAX);
   assert(!pthread_mutex_destroy(&c.bo_lock));
   puts("CPU cache balanced two size mismatches, shared one map and refused counter overflow");
}
