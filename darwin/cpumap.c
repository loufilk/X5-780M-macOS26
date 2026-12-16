// SPDX-License-Identifier: MIT
// Exercise Mesa's actual mapping cache with a transport substituted for IOKit.
#include "ac_darwin_kext.h"
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
struct acd_core { pthread_mutex_t bo_lock; struct acd_kext *kext; struct amdgpu_bo *bos[N48N_MAX_BOS]; };
typedef struct acd_device { bool host_bo; struct acd_core *core; } *acd_device_handle;
typedef struct amdgpu_bo { bool userptr; uint32_t handle, cpu_refs; size_t cpu_size; uint64_t size; void *cpu; } *amdgpu_bo_handle;
static struct acd_core *live;
static struct amdgpu_bo *replacement;
static unsigned released,swept;
static size_t span=4096;
static unsigned opened,closed;
static char memory[16384];
int acd_kext_bo_map(struct acd_kext *k,uint32_t handle,void **addr,size_t *n) {
   assert(handle==3);
   opened++;
   *n=span;*addr=memory;return 0;
}
int acd_kext_bo_unmap(struct acd_kext *k,uint32_t handle,void *addr) {
   if (k) {
      assert(live && addr==memory && handle && handle%4==1 && !live->bos[handle]);
      ++swept;
      return handle==1?-EIO:0;
   }
   assert(handle==3 && addr==memory);
   if (live) {
      assert(!pthread_mutex_trylock(&live->bo_lock));
      assert(!live->bos[3]);
      pthread_mutex_unlock(&live->bo_lock);
   }
   closed++;return 0;
}
int acd_kext_bo_free(struct acd_kext *k, uint32_t handle) {
   assert(handle==3 && live && !pthread_mutex_trylock(&live->bo_lock));
   assert(!live->bos[3]);
   live->bos[3]=replacement;
   pthread_mutex_unlock(&live->bo_lock);
   released++;
   return 0;
}
#include "cpumap.inc"
int main(void) {
   struct acd_core c={.bo_lock=PTHREAD_MUTEX_INITIALIZER};
   struct acd_device dev={.core=&c};
   struct amdgpu_bo bo={.handle=3,.size=8192};
   c.bos[3]=&bo;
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
   live=&c;replacement=&bo;
   for (unsigned i=0;i<2048;i++) {
      struct amdgpu_bo *dying=calloc(1,sizeof(*dying));
      assert(dying);
      *dying=bo;
      dying->cpu_refs=1;
      dying->userptr=!!(i&1);
      c.bos[3]=dying;
      p=NULL;
      assert(acd_bo_cpu_map(&dev,&bo,&p)==-EINVAL && !p);
      assert(acd_bo_cpu_unmap(&dev,&bo)==-EINVAL && bo.cpu_refs==UINT32_MAX);
      assert(acd_bo_free(&dev,&bo)==-EINVAL && released==i);
      assert(!acd_bo_free(&dev,dying));
      assert(c.bos[3]==&bo && released==i+1 && closed==2+(i+2)/2);
   }
   c.bos[3]=NULL;
   c.kext=(struct acd_kext *)&c;
   for(unsigned i=0;i<N48N_MAX_BOS;++i){
      struct amdgpu_bo *b=calloc(1,sizeof(*b));
      assert(b);
      b->handle=i%4==0?i+1:i;
      b->userptr=i%4==2;
      b->cpu=i%4==3?NULL:memory;
      c.bos[i]=b;
   }
   x5_drop_mappings(&c);
   x5_drop_mappings(&c);
   for(unsigned i=0;i<N48N_MAX_BOS;++i)assert(!c.bos[i]);
   assert(swept==1024 && released==2048);
   puts("4096 final slots swept once; 1024 driver mappings selected");
   live=NULL;
   assert(!pthread_mutex_destroy(&c.bo_lock));
   puts("2048 immediate BO replacements; native and host-import releases separated");
   puts("CPU cache balanced two size mismatches, shared one map and refused counter overflow");
}
