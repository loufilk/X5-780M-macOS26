#pragma once
#include <stdint.h>
namespace x5 {
// The lifecycle read lock spans a complete request. The per-client lock
// serializes close against dispatch. Sleep takes the lifecycle write lock.
class VideoLease {
    uintptr_t holder{0};
    static uintptr_t token(const void *p,bool boot) {
        const auto v=reinterpret_cast<uintptr_t>(p);
        return !v || (v&1) ? 0 : v | uintptr_t(boot);
    }
    uintptr_t current() const { return __atomic_load_n(&holder,__ATOMIC_ACQUIRE); }
public:
    bool claim(const void *p,bool boot=false) {
        uintptr_t desired=token(p,boot), expected=0;
        return desired && (__atomic_compare_exchange_n(&holder,&expected,desired,false,
            __ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE) || expected==desired);
    }
    bool held(const void *p,bool boot=false) const {
        const auto t=token(p,boot);
        return t && t==current();
    }
    void release(const void *p) {
        auto expected=current();
        if (expected && (expected & ~uintptr_t(1))==token(p,false))
            __atomic_compare_exchange_n(&holder,&expected,uintptr_t(0),false,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE);
    }
    void revoke() { __atomic_store_n(&holder,uintptr_t(0),__ATOMIC_RELEASE); }
    bool regAllowed(const void *p,uint32_t reg) const {
        if (reg<0x7800 || reg>=0x8000) return true;
        return held(p,true) || (reg==0x7ead && held(p));
    }
};
}
