#pragma once
#include <stdint.h>
namespace x5 {
// BO unmap and release share a client lock with submit. The lock prevents
// publication of another IB while this snapshot is being retired.
template<class Healthy,class Retired,class Pause>
inline bool waitRetired(uint64_t ticket,Healthy healthy,Retired retired,Pause pause){
    while(healthy()){
        if(!ticket || retired()>=ticket) return healthy();
        if(!pause()) return healthy() && retired()>=ticket && healthy();
    }
    return false;
}
}
