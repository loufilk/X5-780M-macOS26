#include "X5Asan.h"
#include <cassert>
#include <cstdlib>
#include <mutex>
#include <cstdint>
#define N48N_MAX_BOS 64
struct Bo { void *cpu; bool userptr; unsigned handle; };
using amdgpu_bo_handle=Bo*;
struct Core { std::mutex bo_lock; Bo *bos[N48N_MAX_BOS]{}; Core *kext; };
struct Device { bool host_bo; Core *core; };
using acd_device_handle=Device*;
static void lock_sim(std::mutex *m){m->lock();}
static void unlock_sim(std::mutex *m){m->unlock();}
#define pthread_mutex_lock lock_sim
#define pthread_mutex_unlock unlock_sim
static Bo replacement{};
static int unmapped=0;
static int acd_kext_bo_unmap(Core*,unsigned,void*){++unmapped;return -2;}
static int acd_kext_bo_free(Core *k,unsigned h){
    std::lock_guard<std::mutex> guard(k->bo_lock);
    assert(!k->bos[h]);
    k->bos[h]=&replacement;
    return h==3?-3:0;
}
/* INSERT RELEASE */
int main(){
    if(!x5_test_boundary())return 9;
    Core k{};k.kext=&k;
    Device d{false,&k};
    for(unsigned i=1;i<64;i++){
        auto b=static_cast<Bo*>(std::calloc(1,sizeof(Bo)));
        assert(b);b->handle=i;b->cpu=&d;b->userptr=i%2==0;
        k.bos[i]=b;
        assert(acd_bo_free(&d,b)==(i==3?-3:i%2?-2:0));
        assert(k.bos[i]==&replacement);
    }
    assert(unmapped==32);
}
