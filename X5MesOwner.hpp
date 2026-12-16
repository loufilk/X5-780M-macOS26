#pragma once
#include "X5Mes.h"
#include "X5Schedule.hpp"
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
    Schedule schedule{};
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
    void reset(){schedule={};__atomic_store_n(&token,uintptr_t(0),__ATOMIC_RELEASE);}
};

// Each mutating call is serialized by the owning user client's lock. The
// lifecycle writer drains external methods before reset. Other clients only
// observe the atomic state and cannot take over an interrupted transaction.
class BootSession {
    MesOwner owner;
    unsigned phase{0};
public:
    unsigned state()const{return owner.state();}
    bool held(const void *who)const{return owner.held(who);}
    bool sealed()const{return state()==X5_COMPLETE;}
    unsigned smu()const{return __atomic_load_n(&phase,__ATOMIC_ACQUIRE);}
    bool begin(const void *who){return owner.begin(who);}
    bool accepts(const void *who,uint64_t msg,uint64_t arg)const{
        if(!held(who))return false;
        switch(smu()){
        case 0:return msg==3 && !arg;
        case 1:return msg==2 && !arg;
        case 2:return msg==0x16 && arg==1;
        default:return false;
        }
    }
    bool acknowledge(const void *who,uint64_t msg,uint64_t arg,uint64_t status,uint64_t result){
        if(!accepts(who,msg,arg))return false;
        if(status!=1 || result>UINT32_MAX || (msg!=0x16 && (!result || result==UINT32_MAX))){
            owner.release(who);
            return false;
        }
        __atomic_add_fetch(&phase,1u,__ATOMIC_RELEASE);
        return true;
    }
    bool seal(const void *who,bool ready){
        if(!held(who) || smu()!=3 || !ready)return false;
        owner.finish();
        return sealed();
    }
    void close(const void *who){owner.release(who);}
    void reset(){__atomic_store_n(&phase,0u,__ATOMIC_RELEASE);owner.reset();}
};
}
