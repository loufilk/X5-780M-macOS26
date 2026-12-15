#pragma once
#include <stdint.h>
typedef struct { int percent,minutes,charging,external,low,thermal,lowPower; } X5Power;
// Signed -1 means the data source provided no valid reading. The inputs for
// capacity must use the same unit. Estimated minutes come from IOPS.
static inline X5Power x5_power(int now,int full,int ac,int charging,int empty,int ready,int thermal,int saver){
    X5Power p={-1,-1,-1,-1,-1,-1,-1};
    if(thermal>=0 && thermal<=3)p.thermal=thermal;
    if(saver==0 || saver==1)p.lowPower=saver;
    if(full>0 && now>=0 && now<=full){
        p.percent=(int)((100ll*now+full/2)/full);
        p.low=(100ll*now<=10ll*full);
    }
    if(ac!=0 && ac!=1)return p;
    p.external=ac;
    if(charging!=0 && charging!=1)return p;
    if(!ac && charging)return p;
    p.charging=charging;
    int minutes=charging?ready:ac?-1:empty;
    if(minutes>0 && minutes<65535)p.minutes=minutes;
    return p;
}
#ifdef __cplusplus
namespace x5 {
// Only a fresh policy response can arm a transition. A wake or a duplicate
// edge cannot consume a decision from an earlier cycle.
class SleepDecision {
    unsigned armed{0};
public:
    void record(unsigned type,unsigned mode){
        __atomic_store_n(&armed,unsigned(type==4 && mode==25),__ATOMIC_RELEASE);
    }
    bool consume(){return __atomic_exchange_n(&armed,0u,__ATOMIC_ACQ_REL)!=0;}
    void reset(){__atomic_store_n(&armed,0u,__ATOMIC_RELEASE);}
};
}
#endif
