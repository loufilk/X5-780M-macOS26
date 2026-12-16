#pragma once
#include <stdint.h>
typedef struct { int percent,minutes,charging,external,low,thermal,lowPower,recovered; } X5Power;
// Signed -1 means the data source provided no valid reading. The inputs for
// capacity must use the same unit. Estimated minutes come from IOPS.
static inline X5Power x5_power(int now,int full,int ac,int charging,int empty,int ready,int thermal,int saver){
    X5Power p={-1,-1,-1,-1,-1,-1,-1,-1};
    if(thermal>=0 && thermal<=3)p.thermal=thermal;
    if(saver==0 || saver==1)p.lowPower=saver;
    if(full>0 && now>=0 && now<=full){
        p.percent=(int)((100ll*now+full/2)/full);
        p.low=(100ll*now<=10ll*full);
        p.recovered=(100ll*now>=15ll*full);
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
typedef struct { int valid,low,hot,ac; } X5Trend;
// Edge bitmask: battery low/recovered, high thermal/recovered, AC transition.
// Unknown samples cannot clear an alert. A five-point deadband prevents chatter.
static inline unsigned x5_trend(X5Trend *t,X5Power p){
    if(!t)return 0;
    unsigned flags=0;
    if(p.percent>=0 && p.percent<=100){
        int low=p.low==1 || (t->low && p.recovered!=1);
        if(low!=t->low)flags|=low?1:2;
        t->low=low;
    }
    if(p.thermal>=0 && p.thermal<=3){
        int hot=p.thermal>=2;
        if(hot!=t->hot)flags|=hot?4:8;
        t->hot=hot;
    }
    if(p.external==0 || p.external==1){
        if(t->valid && p.external!=t->ac)flags|=16;
        t->valid=1;t->ac=p.external;
    }
    return flags;
}
// Difference between continuous and active elapsed time, in milliseconds.
// Return -1 on counter reversal, overflow or excessive sampling latency.
typedef struct { uint64_t continuous,active,span; } X5ClockPair;
static inline int64_t x5_suspended_ms(X5ClockPair a,X5ClockPair b){
    if(!a.continuous || b.continuous<a.continuous || b.active<a.active ||
       a.span>1000000 || b.span>1000000)return -1;
    uint64_t elapsed=b.continuous-a.continuous,active=b.active-a.active;
    if(active>elapsed)return active-elapsed<=a.span+b.span?0:-1;
    uint64_t gap=elapsed-active;
    if(gap<=a.span+b.span)return 0;
    return (int64_t)(gap/1000000u);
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
