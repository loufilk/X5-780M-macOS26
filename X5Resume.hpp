#pragma once
#include <stdint.h>
namespace x5 {
struct Aperture {uint64_t base,length;};
inline bool preserved(Aperture before,Aperture now){
    return before.base && before.length && before.base<=UINT64_MAX-before.length &&
        before.base==now.base && before.length==now.length;
}
}
