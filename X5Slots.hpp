#pragma once
#include <stdint.h>
namespace x5 {
// Mutated only under the client lock. Index zero remains the null handle.
template<unsigned N> struct Slots {
    static_assert(N>=2 && N<=65536,"slot count");
    uint64_t bits[(N+63)/64]{};
    unsigned firstFree() const {
        for(unsigned i=0;i<(N+63)/64;i++){
            uint64_t free=~bits[i] & (i?~uint64_t(0):~uint64_t(1));
            if(free){unsigned h=i*64+unsigned(__builtin_ctzll(free));return h<N?h:N;}
        }
        return N;
    }
    void set(unsigned h,bool valid){
        if(!h || h>=N)return;
        const uint64_t bit=uint64_t(1)<<(h&63);
        if(valid)bits[h/64]|=bit;else bits[h/64]&=~bit;
    }
    unsigned next(unsigned after)const{
        if(after>=N-1)return N;
        const unsigned start=after+1;
        for(unsigned i=start/64;i<(N+63)/64;i++){
            const uint64_t live=bits[i] & (i==start/64?~uint64_t(0)<<(start&63):~uint64_t(0));
            if(live)return i*64+unsigned(__builtin_ctzll(live));
        }
        return N;
    }
};
}
