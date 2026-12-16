// SPDX-License-Identifier: MIT
// Compile the actual production service-selection helper with an owned fake iterator.
#include <stdbool.h>
#include <errno.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef unsigned io_iterator_t,io_service_t;
typedef const char *CFMutableDictionaryRef;
enum {IO_OBJECT_NULL=0,kIOMainPortDefault=0};
static unsigned count,mode,next,released;
static CFMutableDictionaryRef IOServiceMatching(const char *name){
   return mode==1?NULL:name;
}
static int IOServiceGetMatchingServices(unsigned port,const char *name,io_iterator_t *it){
   assert(!port && (!strcmp(name,"PhxBringup") || !strcmp(name,"NMXAccel")));
   if(mode==2)return 7;
   *it=mode==3?0:3;
   return 0;
}
static unsigned IOIteratorNext(unsigned it){assert(it==3);return next<count?++next:0;}
static bool IOIteratorIsValid(unsigned it){assert(it==3);return mode!=4;}
static void IOObjectRelease(unsigned ref){
   assert(ref && ref<=3 && !(released&(1u<<ref)));
   released|=1u<<ref;
}
#include "services.inc"
int main(void) {
   const char *classes[]={"PhxBringup","NMXAccel"};
   for(unsigned i=0;i<2;i++)for(count=0;count<=2;count++)for(mode=0;mode<5;mode++){
      next=released=0;
      unsigned result=900;
      int rc=x5_unique_service(classes[i],&result);
      int expected=mode==1?-ENOMEM:mode==2 || mode==3?-EIO:count>1?-EEXIST:mode==4?-EAGAIN:0;
      assert(rc==expected && result==(rc?900:count));
      if(!rc && result)IOObjectRelease(result);
      assert(released==((mode==0 || mode==4)?(8u|(count?2u:0u)|(count>1?4u:0u)):0));
   }
   puts("30 direct and proxy service lookup cases, balanced iterator and service ownership");
}
