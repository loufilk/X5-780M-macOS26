#pragma once
#include "X5Mes.h"
namespace x5 {
// A single X5 start owns both queue probes. Losing the connection mid-start
// leaves the hardware state unknown until a fresh lifecycle reset.
class MesOwner {
    uintptr_t token{0};
    static constexpr uintptr_t stopped=1,done=3;
    uintptr_t load()const{return __atomic_load_n(&token,__ATOMIC_ACQUIRE);}
    bool replace(uintptr_t before,uintptr_t after){
        return __atomic_compare_exchange_n(&token,&before,after,false,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE);
    }
    static uintptr_t key(const void *p){
        const auto k=reinterpret_cast<uintptr_t>(p);
        return (k&1)?0:k;
    }
public:
    unsigned state()const{
        auto v=load();
        return !v?X5_IDLE:v==done?X5_COMPLETE:v==stopped?X5_INTERRUPTED:X5_RESERVED;
    }
    bool held(const void *who)const{return key(who) && key(who)==load();}
    // Legacy diagnostics are available before reservation. A reserved session
    // and an abandoned session both exclude writes by other clients.
    bool allows(const void *who)const{
        const auto t=load();return !t || (key(who) && key(who)==t);
    }
    bool begin(const void *who){return key(who) && replace(0,key(who));}
    void release(const void *who){if(key(who))replace(key(who),stopped);}
    void finish(){
        auto v=load();
        if(v && !(v&1))replace(v,done);
    }
    void reset(){__atomic_store_n(&token,uintptr_t(0),__ATOMIC_RELEASE);}
};
}
