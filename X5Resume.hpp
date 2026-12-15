#pragma once
#include <stdint.h>
namespace x5 {
// Capture a pending mask after each hardware fence sample. A timeout is
// never a completion. The caller holds the lifecycle writer and GPU lock.
template<class Read,class Pause>
inline bool drain(Read pending,Pause pause,unsigned &mask){
    for(;;){
        mask=pending();
        if(!mask)return true;
        if(!pause()){mask=pending();return !mask;}
    }
}
struct Aperture {uint64_t base,length;};
inline bool preserved(Aperture before,Aperture now){
    return before.base && before.length && before.base<=UINT64_MAX-before.length &&
        before.base==now.base && before.length==now.length;
}
}
